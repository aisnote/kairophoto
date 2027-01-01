// wishes.cpp — see wishes.hpp. The lines are written for KairoPhoto. A line may only speak of what its scene surely shows.
#include "core/wishes.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <mutex>
#include <vector>
#include "core/ai_pass.hpp"
#include "core/lang.hpp"
#include "platform/platform.hpp"

namespace kp {
using json::Value;

namespace {
struct Scene { const char* id; const char* what; std::vector<const char*> zh, en; };   // what: the scene in words, for CLIP
const std::vector<Scene>& scenes() {
    static const std::vector<Scene> s = {
        {"peaks", "高耸的岩石山峰", {"山把最难走的路，留给了看得最远的人。", "石头站了千万年，只借给我们一天的高度。", "新年的第一步，照着山的样子：稳一点，高一点。", "山在那里，不催你，也不送你，只等你抬头。"},
         {"The mountain keeps its longest view for those who climb.", "Stone has stood here for ages; it lent us one afternoon of its height."}},
        {"snowpeak", "白雪覆盖的雪山", {"雪落在山顶，安静得像一年刚刚开始。", "山白了头，仍在等下一个春天。", "去年的脚印都交给雪，新的路，从白处走起。"},
         {"Snow on the summit, quiet as the first page of a year.", "The peaks have gone white, still waiting for spring."}},
        {"valley", "绿色的山谷和群山", {"山谷把风声收好，等你明年再来听。", "满谷的绿都没说话，却像说了许多次欢迎。", "愿你心里常有一座山谷，装得下风，也放得下事。", "群山一层比一层淡，像心事，慢慢走远了。"},
         {"The valley is keeping the wind for your next visit.", "May you carry a valley inside you, wide enough for any weather."}},
        {"sea", "蓝色的大海和海平线", {"海没有尽头，新的一年也刚好没有。", "把旧年交给海，它会替你带走，不问来处。", "浪花碎了又开，像许多个小小的新年。"},
         {"The sea has no last page, and neither does the year ahead.", "Every wave breaks into a small new year of its own."}},
        {"coast", "海边的悬崖和礁石", {"礁石不躲浪，日子久了，浪也对它温柔。", "路到了尽头，海才刚刚开始。", "风从很远的海上来，只为吹一吹你的头发。"},
         {"The rocks never dodge the waves; in time, the waves grew gentle.", "Where the road ends, the sea begins."}},
        {"beach", "沙滩和海浪", {"潮水每天抹平一次沙滩，教人重新开始。", "脚印会被浪收走，那天的笑声不会。", "浪一遍遍地来，像有一句话，总想说得更好。"},
         {"Each tide smooths the sand, and shows us how to begin again.", "The waves took our footprints and left us the day."}},
        {"island", "热带海岛和椰子树", {"椰子树弯着腰，像在听海讲笑话。", "风是咸的，日子是甜的。", "把时钟调成海浪的速度，慢慢过。"},
         {"Salt in the wind, sugar in the days.", "Set the clock to the speed of the waves."}},
        {"sunset", "日落时分橙红色的晚霞", {"太阳落得很慢，像舍不得这一年。", "黄昏把一天的好意，都涂在了天上。", "每一场日落，都是明天悄悄写好的序。", "天边烧成这样，只为送一个普通的日子回家。"},
         {"The sun went down slowly, as if it were fond of the year.", "Every sunset is tomorrow's quiet preface."}},
        {"citynight", "城市夜景和灯光", {"万家灯火里，总有一盏，是为你亮着的。", "城市把星星放低了一些，好让晚归的人看见路。", "夜越深，灯越像一句句没说完的晚安。"},
         {"Among all these lights, one is on for you.", "The city hung its stars low, so late walkers could see."}},
        {"stars", "夜晚的星空和银河", {"星光走了很多年，赶在今夜与你相见。", "抬头的时候，所有烦恼都只有一粒星那么大。", "愿新的一年，你的夜里总有星，路上总有光。"},
         {"This light travelled for years to meet you tonight.", "Look up: every worry shrinks to the size of a star."}},
        {"lake", "平静的湖面和倒影", {"湖水把天空抄了一遍，一个字也没有错。", "水静下来，山就有了两座，心也宽了一倍。", "愿新的一年像这片湖，起风也美，无风也美。"},
         {"The lake copied out the sky and made no mistake.", "Still water, and suddenly there is twice as much world."}},
        {"river", "蜿蜒的河流穿过山间", {"河从不问还有多远，只是一路向前，一路开阔。", "水绕过每一座山，最后都到了海。", "新的一年，愿你像河，有弯路，也有方向。"},
         {"The river never asks how far; it only grows wider.", "May your year run like a river: a few bends, one direction."}},
        {"waterfall", "山间的瀑布", {"水从高处跳下来，才知道自己会唱歌。", "瀑布奔了一整年，还像第一天那样用力。", "愿你有纵身一跃的勇气，也有落地生花的运气。"},
         {"Water learns it can sing the moment it lets go.", "A whole year of falling, and still as eager as the first day."}},
        {"forest", "茂密的森林和大树", {"树从不赶路，一圈一圈，把年岁长成了自己。", "林子深处，风翻着叶子，像在读一封很长的信。", "愿你像树，向下扎根，向上看光。"},
         {"Trees never hurry; ring by ring, they become themselves.", "Deep in the woods, the wind is reading a long letter."}},
        {"autumn", "秋天金黄和红色的树叶", {"叶子红到最好的时候，才肯松手。", "秋天把一年的心事，都写在了叶子上。", "落下的叶子没有走远，它在等春天认出它。"},
         {"The leaves held on until they were at their brightest.", "Autumn wrote the whole year down, one leaf at a time."}},
        {"flowers", "一大片盛开的花海", {"花开得不讲道理，像好运一样，忽然就满了。", "一整片花都朝着光，愿你也是。", "花记得每一个停下来看它的人。"},
         {"They bloomed the way luck arrives: all at once.", "A whole field turned toward the light. May you, too."}},
        {"blossom", "粉色的樱花树", {"风一吹，整条路都在下一场温柔的雪。", "花期很短，所以那天我们走得很慢。", "愿你新的一年，出门有花，归来有灯。"},
         {"One breath of wind, and the road was snowing petals.", "The bloom was brief, so we walked slowly."}},
        {"flower", "一朵花的特写", {"一朵花用了整个季节，只为认真开这一次。", "小小的一朵，也把日子撑得很满。", "靠近一点看，世界温柔得很具体。"},
         {"A whole season's work, for one flower.", "Come closer: the world is gentle in detail."}},
        {"snow", "冬天的雪地", {"雪把世界铺成一张纸，等你写下新年第一行。", "天地都放轻了声音，怕吵醒刚到的新年。", "踩下去咯吱一声，是冬天在跟你打招呼。"},
         {"Snow laid the world out like paper. The first line is yours.", "Everything lowered its voice, so as not to wake the new year."}},
        {"desert", "沙漠和沙丘", {"风把沙丘写了又改，每天都是新的一页。", "荒凉的地方，星星和自己都格外清楚。", "路在沙里会消失，方向在心里不会。"},
         {"The wind rewrites the dunes; every morning is a clean draft.", "Paths vanish in the sand. Direction does not."}},
        {"canyon", "红色岩石的峡谷", {"岩石一层一层，是大地写给时间的日记。", "风和水走了几百万年才到这里，我们不用着急。", "站在时间的边上，才知道今天有多新。"},
         {"Layer on layer, the earth has kept its diary.", "It took ages to carve this. There is no need to rush."}},
        {"grass", "一望无际的草原", {"草一直长到天边，把心事衬得很小。", "风过草原，一万棵草同时点头，说新年好。", "愿你新的一年，抬眼就是辽阔。"},
         {"Grass to the edge of the sky, and worries grown small.", "The wind passed, and ten thousand blades nodded: happy new year."}},
        {"sky", "蓝天和白云", {"云走得不快，却从不回头。", "天空每天换一幅画，从不重样，也从不收费。", "把心事挂在云上，让风带到远一点的地方。"},
         {"Clouds never hurry, and never look back.", "Hang your worries on a cloud and let the wind have them."}},
        {"rainbow", "雨后的彩虹", {"雨下完了，天空补上了一句温柔的话。", "所有等过的雨，都会在某一刻有颜色。", "愿新年里的每场雨，身后都跟着一道彩虹。"},
         {"After the rain, the sky added something kind.", "May every rain this year be followed by colour."}},
        {"fog", "大雾笼罩的风景", {"雾把远方藏起来，好让我们先看清脚下。", "远处若隐若现，像还没说出口的愿望。", "看不清的路，走着走着，就亮了。"},
         {"The mist hid the distance, so we could see our steps.", "Walk on: unclear roads brighten as you go."}},
        {"road", "通向远方的公路或山路", {"路在前面一直展开，像一句没有句号的话。", "风景一直在后退，好日子一直在前头。", "新的一年，远方是空的，心是满的，正好出发。"},
         {"The road went on like a sentence with no full stop.", "The view slips behind us; the good days lie ahead."}},
        {"oldtown", "欧洲小镇的老街和老房子", {"石板路记得很多人的脚步，也记得你的。", "巷子拐个弯，就遇见了一百年前的下午。", "老房子不说话，只把窗一扇一扇，开给阳光。"},
         {"These old stones have learned your footsteps, too.", "One turn of the lane, and it was an afternoon a century ago."}},
        {"harbour", "停着船的港口或运河", {"船靠了岸，还在轻轻晃着昨天的水。", "水路慢，刚好把一个下午走成很长。", "愿你新的一年，出海有风，归港有灯。"},
         {"The boats are home, still rocking on yesterday's water.", "Fair wind going out, a lit harbour coming home."}},
        {"castle", "欧洲的城堡或教堂", {"塔尖指着天空几百年，还没有改主意。", "时间住在这里很久了，偶尔也留我们坐一会儿。", "石头垒起的旧梦，还在等新的客人。"},
         {"The spires have pointed at the sky for centuries, and still mean it.", "Time has lived here long. It let us sit for a while."}},
        {"temple", "亚洲的寺庙和古建筑", {"檐角挑着一点天光，愿望就挂在那里。", "在旧屋檐下站一会儿，心先过了年。", "愿所求皆不急，愿所遇皆安然。"},
         {"A little sky caught on the eaves, and a wish hung there.", "Stand a while under the old roof; the heart arrives first."}},
        {"skyline", "白天的摩天大楼和城市天际线", {"千万扇窗，千万种日子，都在等同一个新年。", "楼长得再高，也要留一扇窗给晚霞。", "在人海里，也愿你走自己的节奏。"},
         {"A million windows, a million lives, one new year.", "However tall it grows, a city keeps a window for the sunset."}},
        {"bridge", "一座横跨河面的大桥", {"走过这座桥，就到了新的一年。", "桥站在水里那么久，只为让两岸不再远。", "风从桥下过，我们从旧年过。"},
         {"Cross this bridge, and it is the new year.", "The wind goes under the bridge; we go over the year."}},
        {"food", "一桌丰盛的饭菜", {"热气升起来的时候，年就到了。", "愿你新的一年，碗里有热汤，身边有人抢。", "人间的好，大半都在一张桌子上。"},
         {"When the steam rises, the year has come home.", "May your bowl be warm and your table crowded."}},
        {"sweet", "一杯咖啡或茶和甜点", {"生活偶尔苦一点，所以有了甜点。", "一杯的工夫，刚好够把旧年说完。", "愿你新的一年，甜得刚刚好。"},
         {"Life is a little bitter now and then; hence dessert.", "One cup is just long enough to talk the old year through."}},
        {"fruit", "新鲜的水果和蔬菜", {"阳光和雨水，把日子一天天熬成了甜。", "泥土从不说漂亮话，只把好的都长出来。", "愿你新的一年，样样新鲜，件件有滋味。"},
         {"Sun and rain, slowly turned to sweetness.", "The earth makes no speeches; it simply grows good things."}},
        {"books", "书本和书桌", {"翻开的书，是给自己留的一扇小门。", "字里行间住着很多人，随时等你去敲门。", "新的一年还是空白页，慢慢写，不着急。"},
         {"An open book is a small door kept for yourself.", "The new year is still a blank page. Write slowly."}},
        {"concert", "演唱会的舞台灯光和观众", {"灯一亮，几千个人就有了同一颗心跳。", "散场以后，那首歌还会跟你走很久。", "愿你新的一年，常有值得大声唱的时候。"},
         {"The lights came up, and thousands shared one heartbeat.", "The song will walk with you long after the show."}},
        {"cat", "一只猫", {"猫打了个哈欠，把旧年也一起打了过去。", "它什么都没说，却把整个下午让给了你。", "愿你新的一年像猫一样，睡得踏实，活得自在。"},
         {"The cat yawned, and the old year was over.", "May you live like a cat this year: sound asleep, entirely free."}},
        {"dog", "一只狗", {"它的尾巴，是家里最准的天气预报：晴。", "你只是出了趟门，它却等成了一个节日。", "新的一年，还请多多陪我散步。"},
         {"Its tail is the most reliable forecast in the house: sunny.", "You only went out for a while; it waited as if for a holiday."}},
        {"bird", "鸟儿", {"翅膀知道方向，剩下的交给风。", "它停了一会儿，把天空借给我们看了一眼。", "愿你新的一年，落得稳，也飞得远。"},
         {"Wings know the way; the rest is up to the wind.", "It paused, and lent us a glimpse of the sky."}},
        {"animal", "野生动物", {"它看了我们一眼，又回去过自己的日子。", "在它的世界里，我们才是难得一见的风景。", "愿你新的一年，自在得像它一样。"},
         {"It looked at us once, and went back to its life.", "In its world, we were the rare sight."}},
        {"alone", "一个人站在风景前的背影", {"一个人站在风里，也可以是很多人的远方。", "走到这里，风景才算真正认识了你。", "把背影留给旧年，把脸朝向新的。"},
         {"The view did not know itself until you stood there.", "Turn your back on the old year, your face to the new."}},
        {"two", "两个人并肩的背影", {"两个人不说话，风景也不会觉得冷清。", "愿新的一年，还有人陪你把风景看完。", "并肩坐一会儿，就是很好的一天。"},
         {"Two people saying nothing, and the view feels complete.", "Side by side for a while: that was a good day."}},
        {"together", "家人或朋友们的合影", {"后来会忘了那天的天气，但记得谁站在身边。", "人到齐了，风景才算完整。", "新的一年，愿照片里的人，一个也不少。"},
         {"We will forget the weather, but not who stood beside us.", "Everyone is here; now the view is complete."}},
        {"child", "孩子在玩耍", {"孩子跑在前面，时间跟在后面追。", "在他们眼里，每一天都是新年。", "慢点长大，世界会一直等你。"},
         {"The child runs ahead, and time runs after.", "Take your time growing up; the world will wait."}},
        {"portrait", "一张人像特写", {"那一刻的光刚好，你也刚好。", "愿新的一年待你，如你待世界一样温柔。", "眼里有光的人，走到哪里都是晴天。"},
         {"The light was just right that day, and so were you.", "May the year be as gentle with you as you are with the world."}},
        {"fireworks", "夜空中的烟花", {"烟花只亮一瞬，抬头的人却记了很久。", "今晚的天空，替所有人说了一句新年快乐。", "把愿望放得高一点，让夜空也听见。"},
         {"Fireworks last a moment; the looking up lasts for years.", "Send the wish up high, where the night can hear it."}},
        {"festive", "圣诞树和节日彩灯", {"灯串一亮，冬天就有了温度。", "一闪一闪的，都是还没拆开的好消息。", "最冷的时候，人间点起了最暖的灯。"},
         {"The lights went on, and winter grew warm.", "Every little light is good news not yet unwrapped."}},
        {"camp", "野外露营的帐篷", {"帐篷很小，却装得下一整片旷野。", "在山野里睡一晚，梦也变得辽阔。", "愿你新的一年，有远行的心，也有扎营的地方。"},
         {"A small tent, with room for the whole wild outdoors.", "Sleep one night out here, and even your dreams grow wide."}},
        {"plane", "从飞机上看到的云和地面", {"在云上看，昨天和明天只隔着一道光。", "飞得再远，也总有一个地方叫回家。", "云海之上，每天都是晴天。"},
         {"From up here, only a line of light divides the days.", "Above the clouds, it is always fine weather."}},
        {"underwater", "水族馆或海底的海洋生物", {"在水里，连光都学会了慢慢走。", "深处也有自己的灯，自顾自地亮着。", "愿你新的一年，轻盈，自在，不怕深。"},
         {"Down here, even light has learned to take its time.", "Be light this year, be free, and unafraid of the deep."}},
        {"room", "家里的室内", {"光从窗口进来，在家里坐了一会儿。", "愿你新的一年，推开门，总有一处是暖的。", "寻常日子安安稳稳，就是最好的年景。"},
         {"The light came in and sat with us a while.", "An ordinary day, safe and sound: the best of years."}},
        // what no line is written for: the general ones
        {"thing", "一件物品或电子产品", {}, {}}, {"text", "一张文字截图或文件", {}, {}}, {"car", "一辆汽车", {}, {}}, {"building", "一栋普通的房子", {}, {}},
        {"garden", "花园和庭院", {"园子不大，四季却一样也没落下。", "种下去的耐心，都会在某天开成花。", "愿你新的一年，有一处小小的园子，放得下闲。"},
         {"A small garden, and not one season missed.", "Patience, once planted, always flowers."}},
    };
    return s;
}
const std::vector<const char*> kAnyZh = {"日子一页页翻过去，好的那些，我们都留了照片。", "旧年走到这里，轻轻合上；新年从这里，慢慢打开。", "有些瞬间不必解释，存下来，就是诗。", "愿你眼里有景，心里有人，脚下有路。"};
const std::vector<const char*> kAnyEn = {"The days turn like pages; we kept pictures of the good ones.", "The old year closes softly here, and here the new one opens.", "Some moments need no words. Keeping them is the poem."};
const std::vector<const char*> kPlaceZh = {"把{p}的风，寄给新的一年。", "{p}还在那里，替我们留着那天的光。"};
const std::vector<const char*> kPlaceEn = {"From {p}, a little wind for the new year.", "{p} is still there, keeping that day's light for us."};
const std::vector<const char*> kDayZh = {"平常的一天，因为看了一眼，就留了下来。", "风景会走，照片替我们慢慢看。"};
const std::vector<const char*> kDayEn = {"An ordinary day, kept because we looked.", "The moment moved on; the picture stayed."};
const std::vector<const char*> kDayPlaceZh = {"想起{p}，先想起那天的光。"};
const std::vector<const char*> kDayPlaceEn = {"Think of {p}, and the light comes back first."};

// does a line speak of the New Year, or of a year beginning or ending?
bool of_new_year(const std::string& s) {
    for (const char* w : {"新年", "新的一年", "旧年", "一年", "去年", "年就到了", "年景", "过了年", "新しい年", "旧年", "よい新年"}) if (s.find(w) != std::string::npos) return true;
    for (size_t p = 0; (p = s.find("year", p)) != std::string::npos; p += 4) if (p + 4 >= s.size() || s[p + 4] != 's') return true;   // "years" may stay
    return false;
}

// the scenes' embeddings: made once (some seconds), kept beside the catalogue for the next start
const std::vector<std::vector<float>>& scene_vectors(Library& lib) {
    static std::mutex mu;
    static std::vector<std::vector<float>> v;
    std::lock_guard<std::mutex> l(mu);
    if (!v.empty()) return v;
    std::string all;
    for (auto& s : scenes()) all += std::string(s.what) + "\n";
    const std::string head = "kp-scenes " + std::to_string(kAiVersion) + " " + std::to_string(std::hash<std::string>{}(all)) + "\n";
    const std::string dir = lib.data() + platform::native("/posters"), path = dir + platform::native("/scenes.bin");
    std::string bytes, err;
    if (platform::exists(path) && platform::read_file(path, bytes, err) && bytes.compare(0, head.size(), head) == 0) {
        const size_t one = (bytes.size() - head.size()) / scenes().size();
        std::vector<std::vector<float>> got;
        for (size_t i = 0; i < scenes().size(); i++) got.push_back(unpack(bytes.substr(head.size() + i * one, one)));
        if (one > 4 && one * scenes().size() + head.size() == bytes.size()) { v = std::move(got); return v; }
    }
    std::vector<std::vector<float>> made;
    bytes = head;
    for (auto& s : scenes()) { made.push_back(text_embedding(lib, s.what)); bytes += pack(made.back()); }
    platform::make_dirs(dir);
    platform::write_file_atomic(path, bytes.data(), bytes.size(), err);
    v = std::move(made);
    return v;
}
}  // namespace

Value photo_wishes(Library& lib, int64_t id, const std::string& lang, bool place, bool new_year) {
    const bool en = lang == "en", ja = lang == "ja";
    std::string emb, town;
    {
        std::lock_guard<std::mutex> l(lib.lock());
        auto s = lib.db().prepare("SELECT emb, place, place_en FROM files WHERE id=?");
        s.bind(1, id);
        if (s.step()) { if (!s.null(0)) emb = s.blob(0); town = place_text(lang, s.null(1) ? "" : s.text(1), s.null(2) ? "" : s.text(2)); }
    }
    town = town.substr(0, town.find(en ? ", " : " · "));

    // each scene's share: a softmax over the scenes, as for the labels
    std::vector<std::pair<double, size_t>> rank;
    if (!emb.empty()) {
        try {
            const std::vector<float> e = unpack(emb);
            const auto& v = scene_vectors(lib);
            double top = -1e9, sum = 0;
            for (size_t i = 0; i < v.size(); i++) {
                double d = 0;
                for (size_t j = 0; j < e.size() && j < v[i].size(); j++) d += double(e[j]) * v[i][j];
                rank.push_back({d * 100, i});
                top = std::max(top, d * 100);
            }
            for (auto& r : rank) { r.first = std::exp(r.first - top); sum += r.first; }
            for (auto& r : rank) r.first /= sum;
            // one or two people from behind look much alike: "two" only when it is sure, else both shares go to one
            std::pair<double, size_t>*one = nullptr, *two = nullptr;
            for (auto& r : rank) { const std::string n = scenes()[r.second].id; if (n == "alone") one = &r; else if (n == "two") two = &r; }
            if (one && two && two->first < 0.75) { one->first += two->first; two->first = 0; }
            std::sort(rank.rbegin(), rank.rend());
        } catch (const std::exception& x) { lib.log("poster", "#" + std::to_string(id), std::string("no line by what the photo shows: ") + x.what()); rank.clear(); }
    }
    // the scenes that surely fit: the first (unless nothing stands out), and those not far behind it
    Value used = Value::array();
    std::vector<std::vector<std::string>> packs;
    for (size_t k = 0; k < rank.size() && k < 3; k++) {
        const Scene& s = scenes()[rank[k].second];
        if (rank[k].first < (k ? 0.15 : 0.24) || rank[k].first < rank[0].first * 0.4 || s.zh.empty()) break;
        std::vector<std::string> lines;
        if (ja) {
            const auto own = japanese_lines().find(s.id);
            if (own != japanese_lines().end()) for (const char* x : own->second) if (new_year || !of_new_year(x)) lines.push_back(x);
        } else for (const char* x : en ? s.en : s.zh) if (new_year || !of_new_year(x)) lines.push_back(x);
        if (!new_year && !ja) {
            const auto more = everyday_lines().find(s.id);
            if (more != everyday_lines().end()) for (const char* x : en ? more->second.en : more->second.zh) lines.push_back(x);
        }
        if (lines.empty()) continue;
        if (lang == "tw") for (auto& x : lines) x = trad(x);
        std::rotate(lines.begin(), lines.begin() + long(size_t(id) % lines.size()), lines.end());      // not the same first line for every such photo
        packs.push_back(lines);
        used.push(Value::object({{"scene", s.id}, {"share", std::round(rank[k].first * 100) / 100}}));
    }
    // two of the first scene, one of the next, and so on; then the photo's town; then what suits any photo
    std::vector<std::string> out;
    for (size_t round = 0; round < 6; round++)
        for (size_t k = 0; k < packs.size(); k++) for (size_t n = 0; n < (k ? 1u : 2u) && !packs[k].empty(); n++) { out.push_back(packs[k].front()); packs[k].erase(packs[k].begin()); }
    if (place && !town.empty()) {
        std::vector<const char*> pl = ja ? japanese_lines().at("{p}") : en ? kPlaceEn : kPlaceZh;
        if (!new_year && !ja) for (const char* x : en ? kDayPlaceEn : kDayPlaceZh) pl.push_back(x);
        for (const char* x : pl) { std::string t = x; if (!new_year && of_new_year(t)) continue; if (lang == "tw") t = trad(t); t.replace(t.find("{p}"), 3, town); out.push_back(t); }
    }
    std::vector<std::string> any;
    for (const char* x : ja ? japanese_lines().at("") : en ? kAnyEn : kAnyZh) if (new_year || !of_new_year(x)) any.push_back(x);
    if (!new_year && !ja) for (const char* x : en ? kDayEn : kDayZh) any.push_back(x);
    if (lang == "tw") for (auto& x : any) x = trad(x);
    std::rotate(any.begin(), any.begin() + long(size_t(id) % any.size()), any.end());
    out.insert(out.end(), any.begin(), any.end());
    Value lines = Value::array();
    for (auto& x : out) lines.push(x);
    return Value::object({{"id", id}, {"scenes", used}, {"lines", lines}});
}

}  // namespace kp
