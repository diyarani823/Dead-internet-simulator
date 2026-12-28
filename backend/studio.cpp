#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <queue>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;
namespace fs = filesystem;

// ---------------- DATA ----------------

struct Account {
    int id;
    string name;
    string username;
    bool bot;
    int score = 0;
    string reason = "No strong signals";
};

struct Post {
    int id;
    int author;
    string text;
    string photo;
};

struct Interaction {
    int actor;
    int postId;
    int target;
    string type;
    string text;
};

struct Config {
    int accounts = 100;
    int botPercent = 20;
    int seed = 42;
};

vector<Account> accounts;
vector<Post> posts;
vector<Interaction> interactions;
Config config;

const vector<string> photos = {
    "future-garden", "future-city", "future-street",
    "future-ship", "future-explorer",
    "live-mountain", "live-kyoto", "live-tokyo",
    "live-coast", "live-lake", "live-stars",
    "live-beach", "live-festival", "live-paint",
    "live-flowers", "live-sunset"
};

const vector<string> captions = {
    "Aster Gardens: vertical ecosystems in a mountain city.",
    "The orbital district comes alive after dark.",
    "A midnight walk through the neon transit quarter.",
    "A deep-space cruiser on its first interstellar survey.",
    "First light on the horizon of a distant world.",
    "A turquoise lake surrounded by mountains.",
    "Evening light along the historic streets of Kyoto.",
    "Neon reflections on a rainy night in Tokyo.",
    "The colorful villages of the Italian coast.",
    "A quiet afternoon on the water.",
    "The Milky Way over snowy peaks.",
    "Sunset at the beach.",
    "A festival night full of color and music.",
    "A study in color and swirling ink.",
    "Golden flowers against a blue sky.",
    "Sunrise over the misty hills."
};

// ---------------- HELPERS ----------------

string lower(string value) {
    for (char& c : value)
        c = char(tolower(static_cast<unsigned char>(c)));
    return value;
}

string json(const string& value) {
    ostringstream out;
    out << '"';

    for (unsigned char c : value) {
        switch (c) {
            case '"':  out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (c < 32)
                    out << "\\u" << hex << setw(4)
                        << setfill('0') << int(c) << dec;
                else out << c;
        }
    }

    out << '"';
    return out.str();
}

string normalized(const string& text) {
    string result;
    for (unsigned char c : text)
        if (isalnum(c)) result += char(tolower(c));
    return result;
}

string decode(const string& text) {
    string result;

    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '+') {
            result += ' ';
        } else if (
            text[i] == '%' && i + 2 < text.size() &&
            isxdigit(static_cast<unsigned char>(text[i + 1])) &&
            isxdigit(static_cast<unsigned char>(text[i + 2]))
        ) {
            result += char(stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            result += text[i];
        }
    }

    return result;
}

map<string, string> parseForm(const string& body) {
    map<string, string> fields;
    istringstream input(body);
    string part;

    while (getline(input, part, '&')) {
        size_t pos = part.find('=');
        if (pos != string::npos) {
            fields[decode(part.substr(0, pos))] =
                decode(part.substr(pos + 1));
        }
    }

    return fields;
}

int number(const map<string, string>& fields, const string& key) {
    if (!fields.count(key))
        throw invalid_argument("Missing field: " + key);

    size_t used = 0;
    int value;

    try {
        value = stoi(fields.at(key), &used);
    } catch (...) {
        throw invalid_argument("Invalid number: " + key);
    }

    if (used != fields.at(key).size())
        throw invalid_argument("Invalid number: " + key);

    return value;
}

bool validPhoto(const string& photo) {
    return find(photos.begin(), photos.end(), photo) != photos.end();
}

bool validUpload(const string& name) {
    if (name.size() < 6 || name.size() > 16 || name[0] != 'u')
        return false;

    size_t dot = name.find('.');
    if (dot == string::npos || dot < 2) return false;

    for (size_t i = 1; i < dot; ++i)
        if (!isdigit(static_cast<unsigned char>(name[i])))
            return false;

    string ext = name.substr(dot);
    return ext == ".jpg" || ext == ".png" || ext == ".webp";
}

bool validAccount(int id) {
    return id >= 1 && id <= int(accounts.size());
}

bool validPost(int id) {
    return id >= 1 && id <= int(posts.size());
}

// ---------------- NAMES ----------------

string displayName(int id) {
    static const vector<string> first = {
        "Maya", "Arjun", "Sofia", "Noah", "Aisha",
        "Leo", "Priya", "Ethan", "Zara", "Daniel",
        "Nina", "Rohan", "Ivy", "Omar", "Lena",
        "Kai", "Meera", "Elena", "Amir", "Chloe",
        "Ravi", "Anika", "Finn", "Sara", "Theo"
    };

    static const vector<string> last = {
        "Chen", "Kapoor", "Reyes", "Morgan", "Rahman",
        "Park", "Shah", "Brooks", "Patel", "Kim",
        "Rivera", "Mehta", "Reed", "Ali", "Costa",
        "Tan", "Bennett", "Santos", "Das", "Martin"
    };

    int index = id - 1;
    return first[index % first.size()] + " " +
        last[(index % first.size() * 7 + index / first.size()) % last.size()];
}

string username(string name) {
    replace(name.begin(), name.end(), ' ', '.');
    return lower(name);
}

// ---------------- SIMULATION ----------------

void simulate(Config next) {
    if (next.accounts < 1 || next.accounts > 500 ||
        next.botPercent < 0 || next.botPercent > 100)
        throw invalid_argument("Invalid simulation settings.");

    config = next;
    accounts.clear();
    posts.clear();
    interactions.clear();

    mt19937 rng(static_cast<unsigned int>(config.seed));
    vector<int> ids;

    for (int id = 1; id <= config.accounts; ++id)
        ids.push_back(id);

    shuffle(ids.begin(), ids.end(), rng);

    int botCount = config.accounts * config.botPercent / 100;
    set<int> bots(ids.begin(), ids.begin() + botCount);

    for (int id = 1; id <= config.accounts; ++id) {
        string name = displayName(id);
        accounts.push_back({
            id, name, username(name), bots.count(id) != 0
        });

        size_t index = (id - 1) % photos.size();
        posts.push_back({
            id, id, captions[index], photos[index]
        });
    }

    if (config.accounts == 1) return;

    uniform_int_distribution<int> targetDist(1, config.accounts);
    uniform_int_distribution<int> countDist(1, 4);
    uniform_int_distribution<int> typeDist(0, 2);

    const vector<string> types = {"like", "comment", "share"};

    for (const auto& a : accounts) {
        bool enthusiastic = !a.bot && a.id % 37 == 0;
        int count = a.bot ? 8 + a.id % 7 :
                    enthusiastic ? 10 : countDist(rng);

        for (int i = 0; i < count; ++i) {
            int target;

            if ((a.bot && a.id % 4 != 1) || enthusiastic) {
                target = a.id % config.accounts + 1;
            } else {
                do {
                    target = targetDist(rng);
                } while (target == a.id);
            }

            string type = a.bot
                ? (a.id % 4 == 2 ? "like" : "comment")
                : enthusiastic ? "comment" : types[typeDist(rng)];

            string text;
            if (type == "comment")
                text = a.bot ? "Great update!" : "Interesting perspective.";

            interactions.push_back({
                a.id, target, target, type, text
            });
        }
    }
}

// ---------------- BOT DETECTION ----------------

void analyze() {
    for (auto& a : accounts) {
        int count = 0;
        map<string, int> comments;
        map<int, int> targets;

        for (const auto& e : interactions) {
            if (e.actor != a.id) continue;
            ++count;
            ++targets[e.target];

            if (e.type == "comment")
                ++comments[normalized(e.text)];
        }

        int maxComment = 0, maxTarget = 0;

        for (const auto& entry : comments)
            maxComment = max(maxComment, entry.second);

        for (const auto& entry : targets)
            maxTarget = max(maxTarget, entry.second);

        a.score = 0;
        a.reason.clear();

        auto signal = [&](int points, const string& reason) {
            a.score += points;
            if (!a.reason.empty()) a.reason += "; ";
            a.reason += reason;
        };

        if (count >= 10)
            signal(35, "High interaction count");

        if (maxComment >= 4)
            signal(35, "Repeated comments");

        if (maxTarget >= 4 && maxTarget * 100 >= count * 75)
            signal(30, "Repeated target");

        if (a.reason.empty())
            a.reason = "No strong signals";
    }
}

// ---------------- GRAPH ----------------

vector<set<int>> buildGraph() {
    vector<set<int>> graph(accounts.size() + 1);

    for (const auto& e : interactions)
        graph[e.actor].insert(e.target);

    return graph;
}

vector<int> bfs(int start) {
    if (!validAccount(start))
        throw invalid_argument("Invalid start account.");

    auto graph = buildGraph();
    vector<bool> visited(accounts.size() + 1, false);
    vector<int> order;
    queue<int> pending;

    visited[start] = true;
    pending.push(start);

    while (!pending.empty()) {
        int current = pending.front();
        pending.pop();
        order.push_back(current);

        for (int next : graph[current]) {
            if (!visited[next]) {
                visited[next] = true;
                pending.push(next);
            }
        }
    }

    return order;
}

vector<int> dfs(int start) {
    if (!validAccount(start))
        throw invalid_argument("Invalid start account.");

    auto graph = buildGraph();
    vector<bool> visited(accounts.size() + 1, false);
    vector<int> pending = {start}, order;

    while (!pending.empty()) {
        int current = pending.back();
        pending.pop_back();

        if (visited[current]) continue;

        visited[current] = true;
        order.push_back(current);

        for (auto it = graph[current].rbegin();
             it != graph[current].rend(); ++it) {
            if (!visited[*it]) pending.push_back(*it);
        }
    }

    return order;
}

string intArray(const vector<int>& values) {
    ostringstream out;
    out << '[';

    for (size_t i = 0; i < values.size(); ++i) {
        if (i) out << ',';
        out << values[i];
    }

    out << ']';
    return out.str();
}

// ---------------- JSON STATE ----------------

string stateJson() {
    analyze();

    int flagged = 0;
    int tp = 0, fp = 0, tn = 0, fn = 0;

    for (const auto& a : accounts) {
        bool predicted = a.score >= 70;
        if (predicted) ++flagged;

        if (predicted && a.bot) ++tp;
        else if (predicted) ++fp;
        else if (a.bot) ++fn;
        else ++tn;
    }

    double precision = tp + fp ? double(tp) / (tp + fp) : 0;
    double recall = tp + fn ? double(tp) / (tp + fn) : 0;
    double f1 = precision + recall
        ? 2 * precision * recall / (precision + recall) : 0;
    double accuracy = accounts.empty()
        ? 0 : double(tp + tn) / accounts.size();

    ostringstream out;

    out << "{\"config\":{\"accounts\":" << config.accounts
        << ",\"botPercent\":" << config.botPercent
        << ",\"seed\":" << config.seed
        << "},\"counts\":{\"accounts\":" << accounts.size()
        << ",\"posts\":" << posts.size()
        << ",\"interactions\":" << interactions.size()
        << ",\"flagged\":" << flagged
        << "},\"evaluation\":{\"precision\":" << precision
        << ",\"recall\":" << recall
        << ",\"f1\":" << f1
        << ",\"accuracy\":" << accuracy
        << "},\"accounts\":[";

    for (size_t i = 0; i < accounts.size(); ++i) {
        if (i) out << ',';
        const auto& a = accounts[i];

        out << "{\"id\":" << a.id
            << ",\"displayName\":" << json(a.name)
            << ",\"username\":" << json(a.username)
            << ",\"score\":" << a.score
            << ",\"reason\":" << json(a.reason) << '}';
    }

    out << "],\"posts\":[";

    for (size_t i = 0; i < posts.size(); ++i) {
        if (i) out << ',';
        const auto& p = posts[i];

        out << "{\"id\":" << p.id
            << ",\"author\":" << p.author
            << ",\"text\":" << json(p.text)
            << ",\"photo\":" << json(p.photo) << '}';
    }

    out << "],\"interactions\":[";

    for (size_t i = 0; i < interactions.size(); ++i) {
        if (i) out << ',';
        const auto& e = interactions[i];

        out << "{\"actor\":" << e.actor
            << ",\"postId\":" << e.postId
            << ",\"target\":" << e.target
            << ",\"type\":" << json(e.type)
            << ",\"text\":" << json(e.text) << '}';
    }

    out << "],\"edges\":[";

    auto graph = buildGraph();
    bool first = true;

    for (size_t i = 1; i < graph.size(); ++i) {
        for (int target : graph[i]) {
            if (!first) out << ',';
            first = false;
            out << '[' << i << ',' << target << ']';
        }
    }

    out << "]}";
    return out.str();
}

// ---------------- INTERACTIONS ----------------

void interact(int actor, int postId,
              const string& type, const string& text) {
    if (!validAccount(actor) || !validPost(postId))
        throw invalid_argument("Invalid account or post.");

    if (type != "like" && type != "comment" && type != "share")
        throw invalid_argument("Invalid interaction type.");

    if (type == "comment" && text.empty())
        throw invalid_argument("Comment cannot be empty.");

    if (text.size() > 2000)
        throw invalid_argument("Comment is too long.");

    if (interactions.size() >= 100000)
        throw invalid_argument("Interaction limit reached.");

    interactions.push_back({
        actor, postId, posts[postId - 1].author, type, text
    });
}

void toggleLike(int actor, int postId) {
    if (!validAccount(actor) || !validPost(postId))
        throw invalid_argument("Invalid account or post.");

    auto matches = [=](const Interaction& e) {
        return e.actor == actor && e.postId == postId && e.type == "like";
    };

    auto found = find_if(interactions.begin(), interactions.end(), matches);

    if (found != interactions.end()) {
        interactions.erase(
            remove_if(interactions.begin(), interactions.end(), matches),
            interactions.end()
        );
    } else {
        interact(actor, postId, "like", "");
    }
}

void addPost(int author, const string& text, const string& photo) {
    if (!validAccount(author))
        throw invalid_argument("Invalid author.");

    if (text.empty() || text.size() > 2000)
        throw invalid_argument("Invalid caption.");

    if (!validPhoto(photo) && !validUpload(photo))
        throw invalid_argument("Invalid photo.");

    if (validUpload(photo) && !fs::exists("Frontend/uploads/" + photo))
        throw invalid_argument("Uploaded image not found.");

    if (posts.size() >= 10000)
        throw invalid_argument("Post limit reached.");

    posts.push_back({
        int(posts.size()) + 1, author, text, photo
    });
}

// ---------------- SAVE AND LOAD ----------------

void saveSnapshot() {
    ofstream out("snapshot.tmp");
    if (!out) throw runtime_error("Cannot write snapshot.");

    out << "NETWORK_STUDIO_1\n";
    out << config.accounts << ' ' << config.botPercent << ' '
        << config.seed << '\n';

    out << accounts.size() << '\n';
    for (const auto& a : accounts)
        out << a.id << ' ' << quoted(a.name) << ' '
            << quoted(a.username) << ' ' << a.bot << '\n';

    out << posts.size() << '\n';
    for (const auto& p : posts)
        out << p.id << ' ' << p.author << ' '
            << quoted(p.text) << ' ' << quoted(p.photo) << '\n';

    out << interactions.size() << '\n';
    for (const auto& e : interactions)
        out << e.actor << ' ' << e.postId << ' ' << e.target << ' '
            << quoted(e.type) << ' ' << quoted(e.text) << '\n';

    out.close();
    if (!out) throw runtime_error("Snapshot write failed.");

    if (!MoveFileExA("snapshot.tmp", "snapshot.txt",
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw runtime_error("Cannot replace snapshot.");
}

void loadSnapshot() {
    ifstream in("snapshot.txt");
    string version;
    Config next;
    size_t count;

    if (!(in >> version) || version != "NETWORK_STUDIO_1")
        throw invalid_argument("No valid snapshot found.");

    if (!(in >> next.accounts >> next.botPercent >> next.seed) ||
        next.accounts < 1 || next.accounts > 500 ||
        next.botPercent < 0 || next.botPercent > 100)
        throw invalid_argument("Invalid snapshot settings.");

    vector<Account> newAccounts;
    vector<Post> newPosts;
    vector<Interaction> newInteractions;

    if (!(in >> count) || count != size_t(next.accounts))
        throw invalid_argument("Invalid account count.");

    for (size_t i = 0; i < count; ++i) {
        Account a{};
        if (!(in >> a.id >> quoted(a.name) >> quoted(a.username) >> a.bot) ||
            a.id != int(i + 1))
            throw invalid_argument("Invalid account.");

        newAccounts.push_back(a);
    }

    if (!(in >> count) || count > 10000)
        throw invalid_argument("Invalid post count.");

    for (size_t i = 0; i < count; ++i) {
        Post p{};
        if (!(in >> p.id >> p.author >> quoted(p.text) >> quoted(p.photo)) ||
            p.id != int(i + 1) || p.author < 1 || p.author > next.accounts ||
            (!validPhoto(p.photo) && !validUpload(p.photo)))
            throw invalid_argument("Invalid post.");

        newPosts.push_back(p);
    }

    if (!(in >> count) || count > 100000)
        throw invalid_argument("Invalid interaction count.");

    for (size_t i = 0; i < count; ++i) {
        Interaction e{};
        if (!(in >> e.actor >> e.postId >> e.target >>
              quoted(e.type) >> quoted(e.text)) ||
            e.actor < 1 || e.actor > next.accounts ||
            e.target < 1 || e.target > next.accounts ||
            e.postId < 1 || e.postId > int(newPosts.size()) ||
            (e.type != "like" && e.type != "comment" && e.type != "share"))
            throw invalid_argument("Invalid interaction.");

        newInteractions.push_back(e);
    }

    config = next;
    accounts = move(newAccounts);
    posts = move(newPosts);
    interactions = move(newInteractions);
}

// ---------------- HTTP SERVER ----------------

struct Request {
    string method, path, body;
    map<string, string> headers;
};

struct Response {
    int status;
    string type, body;
};

string trim(const string& text) {
    size_t start = text.find_first_not_of(" \t\r\n");
    if (start == string::npos) return "";

    size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(start, end - start + 1);
}

string readFile(const string& path) {
    ifstream file(path, ios::binary);
    if (!file) throw runtime_error("File not found: " + path);

    ostringstream out;
    out << file.rdbuf();
    return out.str();
}

Response jsonResponse(const string& body, int status = 200) {
    return {status, "application/json; charset=utf-8", body};
}

Request readRequest(SOCKET client) {
    string data;
    char buffer[4096];
    size_t headerEnd;

    while ((headerEnd = data.find("\r\n\r\n")) == string::npos) {
        int n = recv(client, buffer, sizeof(buffer), 0);
        if (n <= 0) throw runtime_error("Incomplete request.");
        data.append(buffer, n);
        if (data.size() > 32768) throw invalid_argument("Headers too large.");
    }

    Request req;
    istringstream headers(data.substr(0, headerEnd));
    string line, version;

    getline(headers, line);
    istringstream first(line);

    if (!(first >> req.method >> req.path >> version))
        throw invalid_argument("Invalid request.");

    while (getline(headers, line)) {
        size_t colon = line.find(':');
        if (colon != string::npos)
            req.headers[lower(trim(line.substr(0, colon)))] =
                trim(line.substr(colon + 1));
    }

    size_t length = 0;

    if (req.headers.count("content-length")) {
        string value = req.headers.at("content-length");

        if (value.empty() ||
            value.find_first_not_of("0123456789") != string::npos ||
            value.size() > 7)
            throw invalid_argument("Invalid content length.");

        length = stoul(value);
        if (length > 2 * 1024 * 1024)
            throw invalid_argument("Request too large.");
    }

    req.body = data.substr(headerEnd + 4);

    while (req.body.size() < length) {
        int n = recv(client, buffer, sizeof(buffer), 0);
        if (n <= 0) throw runtime_error("Incomplete body.");
        req.body.append(buffer, n);
    }

    req.body.resize(length);
    return req;
}

Response savePhoto(const string& body) {
    string extension;

    if (body.size() >= 3 &&
        static_cast<unsigned char>(body[0]) == 0xff &&
        static_cast<unsigned char>(body[1]) == 0xd8 &&
        static_cast<unsigned char>(body[2]) == 0xff)
        extension = ".jpg";
    else if (body.size() >= 8 &&
        body.compare(0, 8, string("\x89PNG\r\n\x1a\n", 8)) == 0)
        extension = ".png";
    else if (body.size() >= 12 &&
        body.compare(0, 4, "RIFF") == 0 &&
        body.compare(8, 4, "WEBP") == 0)
        extension = ".webp";
    else
        throw invalid_argument("Choose JPEG, PNG or WebP.");

    fs::create_directories("Frontend/uploads");

    int id = 1;
    string name;
    do {
        name = "u" + to_string(id++) + extension;
    } while (fs::exists("Frontend/uploads/" + name));

    ofstream file("Frontend/uploads/" + name, ios::binary);
    file.write(body.data(), static_cast<streamsize>(body.size()));
    file.close();

    if (!file) throw runtime_error("Could not save image.");

    return jsonResponse("{\"photo\":" + json(name) + "}");
}

Response handle(const Request& req) {
    string host = req.headers.count("host")
        ? lower(req.headers.at("host")) : "";

    if (host != "127.0.0.1:8081" && host != "localhost:8081")
        return jsonResponse("{\"error\":\"Invalid host\"}", 403);

    if (req.headers.count("origin") &&
        req.headers.at("origin") != "http://" + host)
        return jsonResponse("{\"error\":\"Invalid origin\"}", 403);

    size_t question = req.path.find('?');
    string path = req.path.substr(0, question);
    string query = question == string::npos ? "" : req.path.substr(question + 1);

    // All website files are inside Frontend.
    if (req.method == "GET") {
        if (path == "/" || path == "/index.html")
            return {200, "text/html; charset=utf-8", readFile("Frontend/index.html")};

        if (path == "/style.css")
            return {200, "text/css; charset=utf-8", readFile("Frontend/style.css")};

        if (path == "/app.js")
            return {200, "text/javascript; charset=utf-8", readFile("Frontend/app.js")};

        if (path == "/credits") {
            if (fs::exists("Frontend/credits.html"))
                return {200, "text/html; charset=utf-8", readFile("Frontend/credits.html")};

            return {200, "text/html; charset=utf-8",
                "<h1>Image credits</h1><p>Future city artwork: Benlisquare, "
                "CC BY-SA 4.0, via Wikimedia Commons.</p>"
                "<p>Other artwork and photos: see the credits.html file "
                "in the original project ZIP.</p>"};
        }

        if (path == "/api/state")
            return jsonResponse(stateJson());

        if (path == "/api/traversal") {
            int start = number(parseForm(query), "start");
            return jsonResponse(
                "{\"bfs\":" + intArray(bfs(start)) +
                ",\"dfs\":" + intArray(dfs(start)) + "}"
            );
        }

        if (path.rfind("/photos/", 0) == 0) {
            string name = path.substr(8);

            if (name.size() > 4 &&
                name.substr(name.size() - 4) == ".jpg" &&
                validPhoto(name.substr(0, name.size() - 4)))
                return {200, "image/jpeg", readFile("Frontend/photos/" + name)};

            // Correct avatar path: studio/avatar1.jpg through avatar8.jpg.
            if (name.size() == 18 &&
                name.substr(0, 13) == "studio/avatar" &&
                name[13] >= '1' && name[13] <= '8' &&
                name.substr(14) == ".jpg")
                return {200, "image/jpeg", readFile("Frontend/photos/" + name)};
        }

        if (path.rfind("/uploads/", 0) == 0) {
            string name = path.substr(9);

            if (validUpload(name)) {
                string type = "image/jpeg";
                if (name.substr(name.find('.')) == ".png") type = "image/png";
                if (name.substr(name.find('.')) == ".webp") type = "image/webp";

                return {200, type, readFile("Frontend/uploads/" + name)};
            }
        }
    }

    if (req.method == "POST") {
        if (path == "/api/photo") return savePhoto(req.body);

        if (req.body.size() > 16384)
            throw invalid_argument("Form too large.");

        auto fields = parseForm(req.body);

        if (path == "/api/simulate") {
            simulate({
                number(fields, "accounts"),
                number(fields, "botPercent"),
                number(fields, "seed")
            });
        } else if (path == "/api/post") {
            addPost(number(fields, "author"),
                    fields.at("text"), fields.at("photo"));
        } else if (path == "/api/like") {
            toggleLike(number(fields, "actor"), number(fields, "postId"));
        } else if (path == "/api/interact") {
            int actor = number(fields, "actor");
            int postId = number(fields, "postId");
            string type = fields.at("type");
            string text = fields.count("text") ? fields.at("text") : "";

            if (type == "like") toggleLike(actor, postId);
            else interact(actor, postId, type, text);
        } else if (path == "/api/save") {
            saveSnapshot();
            return jsonResponse("{\"message\":\"Snapshot saved\"}");
        } else if (path == "/api/load") {
            loadSnapshot();
        } else {
            return jsonResponse("{\"error\":\"Not found\"}", 404);
        }

        return jsonResponse(stateJson());
    }

    return jsonResponse("{\"error\":\"Not found\"}", 404);
}

void sendResponse(SOCKET client, const Response& response) {
    string reason = response.status == 200 ? "OK" :
                    response.status == 400 ? "Bad Request" :
                    response.status == 403 ? "Forbidden" :
                    response.status == 404 ? "Not Found" :
                    "Internal Server Error";

    string header = "HTTP/1.1 " + to_string(response.status) + " " + reason +
        "\r\nContent-Type: " + response.type +
        "\r\nContent-Length: " + to_string(response.body.size()) +
        "\r\nConnection: close"
        "\r\nCache-Control: no-store"
        "\r\nX-Content-Type-Options: nosniff\r\n\r\n";

    string data = header + response.body;
    size_t sent = 0;

    while (sent < data.size()) {
        int n = send(client, data.data() + sent,
                     int(min<size_t>(data.size() - sent, 65536)), 0);

        if (n <= 0) break;
        sent += n;
    }
}

// ---------------- MAIN ----------------

int main() {
    try {
        simulate(Config{});
    } catch (const exception& error) {
        cerr << error.what() << '\n';
        return 1;
    }

    WSADATA wsa{};

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        cerr << "Windows networking initialization failed.\n";
        return 1;
    }

    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

    if (server == INVALID_SOCKET) {
        cerr << "Could not create server socket.\n";
        WSACleanup();
        return 1;
    }

    BOOL exclusive = TRUE;
    setsockopt(server, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
               reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(8081);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address))
            == SOCKET_ERROR ||
        listen(server, SOMAXCONN) == SOCKET_ERROR) {
        cerr << "Port 8081 is already in use or unavailable.\n";
        closesocket(server);
        WSACleanup();
        return 1;
    }

    cout << "Network Studio is running!\n";
    cout << "Open http://127.0.0.1:8081\n";
    cout << "Press Ctrl+C to stop.\n";

    while (true) {
        SOCKET client = accept(server, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;

        DWORD timeout = 5000;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO,
                   reinterpret_cast<const char*>(&timeout), sizeof(timeout));

        Response response;

        try {
            response = handle(readRequest(client));
        } catch (const invalid_argument& error) {
            response = jsonResponse("{\"error\":" + json(error.what()) + "}", 400);
        } catch (const out_of_range&) {
            response = jsonResponse("{\"error\":\"Missing or invalid field\"}", 400);
        } catch (const exception& error) {
            response = jsonResponse("{\"error\":" + json(error.what()) + "}", 500);
        }

        sendResponse(client, response);
        closesocket(client);
    }

    closesocket(server);
    WSACleanup();
    return 0;
}