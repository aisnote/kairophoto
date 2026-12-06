// server.cpp — HTTP on the local network (cpp-httplib): the page, a JSON API over the catalogue, thumbnails, previews made
// on demand, originals (with byte ranges, so videos can be seeked), and moving to the trash and back.
#define CPPHTTPLIB_THREAD_POOL_COUNT 16
#include "httplib.h"
#include "web/server.hpp"
#include <atomic>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include "core/ai_pass.hpp"
#include "core/analyze.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

static bool same_secret(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char d = 0;
    for (size_t i = 0; i < a.size(); i++) d |= (unsigned char)(a[i] ^ b[i]);
    return d == 0;
}
static std::string cookie_value(const httplib::Request& req, const std::string& name) {
    const std::string c = req.get_header_value("Cookie");
    size_t p = 0;
    while (p < c.size()) {
        while (p < c.size() && (c[p] == ' ' || c[p] == ';')) p++;
        const size_t eq = c.find('=', p), end = c.find(';', p);
        if (eq == std::string::npos) break;
        if (c.compare(p, eq - p, name) == 0) return c.substr(eq + 1, (end == std::string::npos ? c.size() : end) - eq - 1);
        p = end == std::string::npos ? c.size() : end + 1;
    }
    return "";
}
static void send_json(httplib::Response& res, const Value& v, int status = 200) {
    res.status = status;
    res.set_header("Cache-Control", "no-store");
    res.set_content(v.dump(), "application/json; charset=utf-8");
}
static std::string mime_of(const std::string& ext) {
    static const std::map<std::string, std::string> m = {{"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"png", "image/png"}, {"webp", "image/webp"},
                                                         {"gif", "image/gif"}, {"heic", "image/heic"}, {"heif", "image/heif"}, {"avif", "image/avif"},
                                                         {"mp4", "video/mp4"}, {"m4v", "video/mp4"}, {"mov", "video/mp4"}, {"webm", "video/webm"},
                                                         {"mkv", "video/x-matroska"}, {"avi", "video/x-msvideo"}};
    auto i = m.find(ext);
    return i == m.end() ? "application/octet-stream" : i->second;
}
static void serve_file(httplib::Response& res, const std::string& path, const std::string& mime, bool immutable) {
    uint64_t size = 0;
    int64_t mt = 0;
    if (!platform::stat_file(path, size, mt)) { res.status = 404; return; }
    if (immutable) res.set_header("Cache-Control", "private, max-age=31536000, immutable");
    res.set_content_provider(size_t(size), mime, [path](size_t offset, size_t length, httplib::DataSink& sink) {
        std::string buf, err;
        const size_t chunk = std::min<size_t>(length, size_t(1) << 20);
        if (!platform::read_part(path, offset, chunk, buf, err) || buf.empty()) return false;
        return sink.write(buf.data(), buf.size());
    });
}
static std::vector<int64_t> ids_of(const Value& body) {
    std::vector<int64_t> ids;
    for (auto& v : body["ids"].items()) ids.push_back(v.integer());
    return ids;
}

// The one clean-up job of the server (see /api/job in serve()).
struct CleanupJob {
    std::mutex mu;
    std::thread th;
    std::atomic<bool> stop{false};
    std::string kind, error;
    bool all = false, running = false, stopped = false;
    int64_t started_ms = 0, finished_ms = 0, total = 0, total_bytes = 0, checked = 0, done = 0, done_bytes = 0;
    Value skipped = Value::array();

    void reset(const std::string& k, bool a) {    // mu held
        kind = k; all = a; error.clear();
        running = true; stopped = false; stop = false;
        started_ms = platform::now_ms(); finished_ms = 0;
        total = total_bytes = checked = done = done_bytes = 0;
        skipped = Value::array();
    }
    Value json_unlocked() const {
        return Value::object({{"kind", kind}, {"all", all}, {"running", running}, {"stopped", stopped}, {"error", error},
                              {"started_ms", started_ms}, {"finished_ms", finished_ms}, {"total", total}, {"total_bytes", total_bytes},
                              {"checked", checked}, {"done", done}, {"done_bytes", done_bytes}, {"skipped", skipped}});
    }
    Value json() { std::lock_guard<std::mutex> l(mu); return json_unlocked(); }
    void run(Library& lib) {
        int64_t after = 0;
        try {
            do {
                const Value r = kind == "copies" ? lib.trash_copies(false, after, 5000, false) : lib.empty_trash(all, false, after, 5000);
                std::lock_guard<std::mutex> l(mu);
                checked += r["checked"].integer();
                done += kind == "copies" ? r["moved"].integer() : r["deleted"].integer();
                done_bytes += kind == "copies" ? r["moved_bytes"].integer() : r["deleted_bytes"].integer();
                for (auto& x : r["skipped"].items()) if (skipped.size() < 200) skipped.push(x);
                after = r["next"].integer();
            } while (after && !stop);
            if (kind == "copies" && done) lib.regroup();
        } catch (const std::exception& e) {
            lib.log("job", kind, e.what());
            std::lock_guard<std::mutex> l(mu);
            error = e.what();
        }
        std::lock_guard<std::mutex> l(mu);
        stopped = after != 0;
        running = false;
        finished_ms = platform::now_ms();
    }
};

int serve(Library& lib, const ServeOptions& opt) {
    CleanupJob job;
    std::string token = lib.setting("web_token");
    if (token.empty()) { token = platform::random_token(16); lib.set_setting("web_token", token); }
    const Tools tools = find_tools();
    httplib::Server svr;
    std::mutex preview_mu;
    std::map<std::string, std::shared_ptr<std::mutex>> preview_locks;

    auto authed = [&](const httplib::Request& req) {
        return opt.no_token || same_secret(cookie_value(req, "kp"), token) || same_secret(req.get_param_value("t"), token);
    };
    svr.set_pre_routing_handler([&](const httplib::Request& req, httplib::Response& res) {
        if (req.path == "/" && same_secret(req.get_param_value("t"), token)) {     // the address printed at start: remember it, then a clean URL
            res.set_header("Set-Cookie", "kp=" + token + "; Path=/; Max-Age=31536000; HttpOnly; SameSite=Strict");
            res.set_redirect("/");
            return httplib::Server::HandlerResponse::Handled;
        }
        if (!authed(req)) {
            res.status = 401;
            res.set_content("<!doctype html><meta charset=utf-8><title>KairoPhoto</title><p style='font:16px sans-serif;margin:40px'>需要访问令牌：请用 "
                            "<code>kairophoto serve</code> 启动时打印的链接打开（带 <code>?t=</code>）。",
                            "text/html; charset=utf-8");
            return httplib::Server::HandlerResponse::Handled;
        }
        // changes only from the page itself: a header other sites cannot send without asking
        if (req.method == "POST" && req.get_header_value("X-KairoPhoto") != "1") { res.status = 403; return httplib::Server::HandlerResponse::Handled; }
        return httplib::Server::HandlerResponse::Unhandled;
    });

    svr.Get("/", [&](const httplib::Request&, httplib::Response& res) {
        res.set_header("Cache-Control", "no-store");
        res.set_content(kIndexHtml, "text/html; charset=utf-8");
    });
    const bool ai_on = ai_status(lib).available;
    svr.Get("/api/stats", [&](const httplib::Request&, httplib::Response& res) {
        Value s = lib.stats();
        s.set("ai", Value::object({{"available", ai_on}, {"looked_at", lib.ai_done()}}));
        send_json(res, s);
    });
    // search by description: the text through CLIP's text encoder, then the nearest pictures
    svr.Get("/api/search", [&](const httplib::Request& req, httplib::Response& res) {
        if (!ai_on) { send_json(res, Value::object({{"error", "no AI: search by description needs OpenVINO and the models"}}), 400); return; }
        try {
            Value f = Value::object();
            for (const char* k : {"category", "kind", "flag", "from", "to", "status", "place", "country"}) if (req.has_param(k) && !req.get_param_value(k).empty()) f.set(k, req.get_param_value(k));
            for (const char* k : {"suggest", "grouped"}) if (req.get_param_value(k) == "1") f.set(k, true);
            const int limit = req.has_param("limit") ? std::clamp(std::atoi(req.get_param_value("limit").c_str()), 1, 1000) : 300;
            send_json(res, lib.search(text_embedding(lib, req.get_param_value("text")), f, limit));
        } catch (const std::exception& e) { lib.log("web", "/api/search", e.what()); send_json(res, Value::object({{"error", e.what()}}), 500); }
    });
    svr.Get("/api/files", [&](const httplib::Request& req, httplib::Response& res) {
        Value f = Value::object();
        for (const char* k : {"category", "kind", "flag", "q", "from", "to", "sort", "status", "place", "country", "count", "tiny"})
            if (req.has_param(k) && !req.get_param_value(k).empty()) f.set(k, req.get_param_value(k));
        for (const char* k : {"limit", "offset", "group", "event", "person"}) if (req.has_param(k)) f.set(k, int64_t(std::atoll(req.get_param_value(k).c_str())));
        for (const char* k : {"suggest", "grouped"}) if (req.get_param_value(k) == "1") f.set(k, true);
        send_json(res, lib.query(f));
    });
    // how many files each month holds, for the files of a filter (the fast-scroll thumb: the month at any place at once)
    svr.Get("/api/timeline", [&](const httplib::Request& req, httplib::Response& res) {
        Value f = Value::object();
        for (const char* k : {"category", "kind", "flag", "q", "from", "to", "sort", "status", "place", "country"})
            if (req.has_param(k) && !req.get_param_value(k).empty()) f.set(k, req.get_param_value(k));
        for (const char* k : {"group", "event", "person"}) if (req.has_param(k)) f.set(k, int64_t(std::atoll(req.get_param_value(k).c_str())));
        for (const char* k : {"suggest", "grouped"}) if (req.get_param_value(k) == "1") f.set(k, true);
        send_json(res, lib.timeline(f));
    });
    svr.Get(R"(/api/file/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
        Value v = lib.file(std::atoll(req.matches[1].str().c_str()));
        if (v.is_null()) send_json(res, Value::object({{"error", "no such file"}}), 404); else send_json(res, v);
    });
    svr.Get("/api/groups", [&](const httplib::Request& req, httplib::Response& res) {
        const int limit = req.has_param("limit") ? std::atoi(req.get_param_value("limit").c_str()) : 50;
        const int offset = req.has_param("offset") ? std::atoi(req.get_param_value("offset").c_str()) : 0;
        Value g = lib.groups(req.get_param_value("kind"), std::clamp(limit, 1, 500), std::max(0, offset));
        // the members' details, so that the page needs one request per page of groups
        Value ids = Value::array();
        for (auto& x : g["list"].items()) for (auto& id : x["files"].items()) ids.push(id);
        if (ids.size()) g.set("files", lib.query(Value::object({{"ids", ids}, {"limit", int64_t(5000)}, {"sort", "group"}}))["files"]);
        send_json(res, g);
    });
    svr.Get("/api/events", [&](const httplib::Request& req, httplib::Response& res) {
        auto num = [&](const char* k, int d) { return req.has_param(k) ? std::atoi(req.get_param_value(k).c_str()) : d; };
        send_json(res, lib.events(std::clamp(num("limit", 60), 1, 500), std::max(0, num("offset", 0)), std::max(1, num("min", 3))));
    });
    svr.Get("/api/places", [&](const httplib::Request&, httplib::Response& res) { send_json(res, lib.places(200)); });
    svr.Get("/api/persons", [&](const httplib::Request& req, httplib::Response& res) {
        const int min = req.has_param("min") ? std::max(1, std::atoi(req.get_param_value("min").c_str())) : 2;
        send_json(res, lib.persons(min, req.get_param_value("hidden") == "1"));
    });
    // a person: {id, name} names it ("" removes the name), {id, hidden} hides it or shows it again, {id, into} merges it
    // into another; {face} with remove: that face is nobody
    svr.Post("/api/person", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            const Value b = Value::parse(req.body);
            if (b.has("face")) lib.remove_face(b["face"].integer());
            else if (b.has("into")) lib.merge_persons(b["id"].integer(), b["into"].integer());
            else if (b.has("hidden")) lib.hide_person(b["id"].integer(), b["hidden"].boolean());
            else if (b.has("name")) lib.name_person(b["id"].integer(), b["name"].str());
            else throw std::runtime_error("nothing to do");
            send_json(res, Value::object({{"ok", true}}));
        } catch (const std::exception& e) { send_json(res, Value::object({{"error", e.what()}}), 400); }
    });
    svr.Get(R"(/face/(\d+)\.webp)", [&](const httplib::Request& req, httplib::Response& res) {
        const std::string key = lib.face_crop(std::atoll(req.matches[1].str().c_str()));
        if (key.empty()) { res.status = 404; return; }
        serve_file(res, lib.face_path(key), "image/webp", true);
    });
    auto row_of = [&](const httplib::Request& req, Value& v) {
        v = lib.file(std::atoll(req.matches[1].str().c_str()));
        return !v.is_null();
    };
    svr.Get(R"(/thumb/(\d+)\.webp)", [&](const httplib::Request& req, httplib::Response& res) {
        Value v;
        if (!row_of(req, v) || v["thumb"].str().empty()) { res.status = 404; return; }
        serve_file(res, lib.thumb_path(v["thumb"].str()), "image/webp", true);
    });
    svr.Get(R"(/preview/(\d+)\.webp)", [&](const httplib::Request& req, httplib::Response& res) {
        Value v;
        if (!row_of(req, v) || v["thumb"].str().empty()) { res.status = 404; return; }
        const std::string key = v["thumb"].str(), out = lib.preview_path(key);
        std::shared_ptr<std::mutex> one;
        { std::lock_guard<std::mutex> l(preview_mu); auto& p = preview_locks[key]; if (!p) p = std::make_shared<std::mutex>(); one = p; }
        {
            std::lock_guard<std::mutex> l(*one);                          // the same preview is made once
            const std::string src = v["status"].str() == "trashed" ? v["trash_path"].str() : v["path"].str();
            std::string err;
            if (!platform::exists(out) && !make_preview(src, v["ext"].str(), v["kind"].str(), out, tools, err)) {
                lib.log("web", src, "the large picture could not be made: " + err);
                serve_file(res, lib.thumb_path(key), "image/webp", false);  // the thumbnail rather than nothing
                return;
            }
        }
        serve_file(res, out, "image/webp", true);
    });
    svr.Get(R"(/original/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
        Value v;
        if (!row_of(req, v)) { res.status = 404; return; }
        const std::string src = v["status"].str() == "trashed" ? v["trash_path"].str() : v["path"].str();
        if (req.get_param_value("download") == "1") {
            const std::string name = src.substr(src.find_last_of("\\/") + 1);
            res.set_header("Content-Disposition", "attachment; filename*=UTF-8''" + httplib::detail::encode_url(name));
        }
        serve_file(res, src, mime_of(v["ext"].str()), false);
    });
    auto change = [&](bool to_trash) {
        return [&, to_trash](const httplib::Request& req, httplib::Response& res) {
            try {
                const Value body = Value::parse(req.body);
                const auto ids = ids_of(body);
                const bool dry = body["dry_run"].boolean();
                send_json(res, Value::object({{"results", to_trash ? lib.trash(ids, dry) : lib.restore(ids, dry)}}));
            } catch (const std::exception& e) { send_json(res, Value::object({{"error", e.what()}}), 400); }
        };
    };
    svr.Post("/api/trash", change(true));
    svr.Post("/api/restore", change(false));
    // The long clean-ups (every extra exact copy to the trash, emptying the trash) run here, in the server, as one job at a
    // time: the page starts it, asks how it goes and may stop it. Closing or reloading the page, or the phone going to
    // sleep, changes nothing. The work goes in steps of a few seconds (each file is checked on disk first); the groups
    // are worked out again once, at the end.
    //   POST /api/job {kind: "copies" | "empty", all?}: starts it (409 while one runs)
    //   GET  /api/job: {kind, all, running, stopped, error, started_ms, finished_ms, total, total_bytes, checked, done,
    //                   done_bytes, skipped[]}   (kind "" when none has run since the server started)
    //   POST /api/job/stop: it stops after the step it is in
    svr.Get("/api/job", [&](const httplib::Request&, httplib::Response& res) { send_json(res, job.json()); });
    svr.Post("/api/job/stop", [&](const httplib::Request&, httplib::Response& res) {
        job.stop = true;
        send_json(res, job.json());
    });
    svr.Post("/api/job", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            const Value b = Value::parse(req.body);
            const std::string kind = b["kind"].str();
            if (kind != "copies" && kind != "empty") throw std::runtime_error("kind: copies or empty");
            const bool all = b["all"].boolean();
            std::lock_guard<std::mutex> l(job.mu);
            if (job.running) { send_json(res, Value::object({{"error", "a clean-up is already running"}}), 409); return; }
            // what there is to do, from the catalogue (quick): the job's total
            const Value plan = kind == "copies" ? lib.trash_copies(true, 0, 0) : lib.empty_trash(all, true, 0, 0);
            if (job.th.joinable()) job.th.join();
            job.reset(kind, all);
            job.total = kind == "copies" || all ? plan["files"].integer() : plan["copies"].integer();
            job.total_bytes = kind == "copies" || all ? plan["bytes"].integer() : plan["copies_bytes"].integer();
            job.th = std::thread([&lib, &job = job] { job.run(lib); });
            send_json(res, job.json_unlocked());
        } catch (const std::exception& e) { send_json(res, Value::object({{"error", e.what()}}), 400); }
    });
    // the counts before starting (dry_run), and the same work in steps called by the caller (after, next):
    // {dry_run, after[, all]}
    svr.Post("/api/trash-copies", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            const Value b = Value::parse(req.body);
            send_json(res, lib.trash_copies(b["dry_run"].boolean(), b["after"].integer(), 3000));
        } catch (const std::exception& e) { send_json(res, Value::object({{"error", e.what()}}), 400); }
    });
    svr.Post("/api/empty-trash", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            const Value b = Value::parse(req.body);
            send_json(res, lib.empty_trash(b["all"].boolean(), b["dry_run"].boolean(), b["after"].integer(), 3000));
        } catch (const std::exception& e) { send_json(res, Value::object({{"error", e.what()}}), 400); }
    });

    // the tiny pictures still missing, made in the background (some minutes for 100 000 files, once)
    std::atomic<bool> stop_tinies{false};
    std::thread tinies([&] { lib.make_tinies(&stop_tinies); });
    const std::string q = opt.no_token ? "" : "?t=" + token;
    std::printf("KairoPhoto: the catalogue at %s\nopen one of these in a browser on this network (%s):\n", lib.data().c_str(),
                opt.no_token ? "no access token: anyone on this network can open it" : "the link carries the access token");
    std::printf("  http://127.0.0.1:%d/%s\n", opt.port, q.c_str());
    if (opt.host == "0.0.0.0") for (auto& a : platform::lan_addresses()) std::printf("  http://%s:%d/%s\n", a.c_str(), opt.port, q.c_str());
    std::printf("Ctrl+C stops it.\n");
    std::fflush(stdout);
    const bool listened = svr.listen(opt.host, opt.port);
    stop_tinies = true;
    tinies.join();
    job.stop = true;
    if (job.th.joinable()) job.th.join();
    if (!listened) { std::fprintf(stderr, "kairophoto: cannot listen on %s:%d (in use?)\n", opt.host.c_str(), opt.port); return 1; }
    return 0;
}

}  // namespace kp
