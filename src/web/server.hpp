// server.hpp — the web page: browse, filter, look at duplicates, move to the trash and back. One token guards it all.
#pragma once
#include <string>
#include "core/library.hpp"
#include "json/json.hpp"

namespace kp {

struct ServeOptions {
    std::string host = "0.0.0.0";        // every address of this machine: the page is meant for the local network
    int port = 8642;
    bool no_token = false;               // anyone who can reach the port may open the page (a home network); the address has no ?t=
};

// Runs until the process is stopped. Prints the addresses to open (with the token, unless no_token) on stdout.
int serve(Library& lib, const ServeOptions& opt);

// Asks the web page's program running on this computer (the same catalogue): GET, or POST when body is not null. Throws
// std::runtime_error with what it said, or that it is not running.
json::Value ask_server(Library& lib, int port, const std::string& path, const json::Value& body = json::Value());

extern const char* kIndexHtml;           // the page (src/web/index.html, built in)

}  // namespace kp
