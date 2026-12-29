#include "shared/sync/webdav.h"
#include <cstdio>

int main() {
    SettingsStore store{"settings.json"};
    const std::string url = "https://localhost/settings.json";
    for (int i = 0; i < 100000; ++i) {
        Settings value{i % 16, bool(i % 2), bool(i % 3)}, parsed{};
        std::string json = settings_json(value);
        if (!parse_settings(json, parsed) || json != settings_json(parsed) ||
            parse_settings(json + "x", parsed) || !valid_endpoint(url) ||
            strong_tag("W/\"1\"") || !strong_tag("\"1\"")) return 1;
        if (i % 100) continue;
        if (!store.save(value)) return 2;
        // Exercise repeated reads and metadata replacements without network latency.
        int calls = 0;
        auto same = [&](const std::string *body, const std::string &) {
            ++calls;
            return DavReply{body ? 405 : 200, json, "\"1\""};
        };
        if (sync_settings(store, url, true, same) != SyncResult::ok || calls != 1)
            return 3;
    }
    puts("100000 settings round trips and 1000 sync cycles OK");
}
