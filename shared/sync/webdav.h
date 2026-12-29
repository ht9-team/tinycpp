#ifndef TCPP_WEBDAV_H
#define TCPP_WEBDAV_H
#include "../config/store.h"
#include <thread>
#include <chrono>

struct DavReply {
    int status = 0;
    std::string body, tag;
};

enum class SyncResult { ok, conflict, invalid, network, storage };

inline bool strong_tag(const std::string &tag) {
    if (tag.size() < 2 || tag.size() > 256 || tag.front() != '"' || tag.back() != '"') return false;
    for (size_t i = 1; i + 1 < tag.size(); ++i) {
        unsigned char c = tag[i];
        if (c <= 32 || c >= 127 || c == '"') return false;
    }
    return true;
}

inline bool valid_endpoint(const std::string &url) {
    if (url.size() > 2048 || url.compare(0, 8, "https://") || url.find('/', 8) == 8 ||
        url.find('/', 8) == std::string::npos || url.back() == '/') return false;
    for (unsigned char c : url)
        if (c <= 32 || c >= 127 || c == '@' || c == '#' || c == '?' || c == 92) return false;
    return true;
}

// Transport returns a bounded response. A null body means GET. PUT must carry
// the supplied strong ETag or "*" (create-only). Never retry writes blindly.
template<class Transport>
SyncResult sync_settings(const SettingsStore &store, const std::string &url,
                         bool upload, Transport request) {
    if (!valid_endpoint(url)) return SyncResult::invalid;
    Settings current{}, remote{};
    if (!store.load(current)) return SyncResult::storage;
    const std::string local = settings_json(current);
    const Path meta = store.path + TCPP_PATH(".dav");
    std::string saved;
    if (!read_small(meta, saved, true)) return SyncResult::storage;
    std::string tag;
    if (saved.compare(0, url.size() + 1, url + "\n") == 0)
        tag = saved.substr(url.size() + 1);
    auto keep = [&](const DavReply &r) {
        return strong_tag(r.tag) && replace_file(meta, url + "\n" + r.tag);
    };
    auto conflict = [&](const Settings &other) {
        return replace_file(store.path + TCPP_PATH(".remote"), settings_json(other))
            ? SyncResult::conflict : SyncResult::storage;
    };
    auto fetch = [&]() {
        DavReply result = request(nullptr, "");
        // Some DAV servers publish a weak validator for files younger than
        // one second. Refresh only the read, never duplicate a PUT.
        if (result.status == 200 && result.tag.compare(0, 2, "W/") == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1200));
            result = request(nullptr, "");
        }
        return result;
    };
    DavReply get = fetch();
    if (get.status == 200) {
        if (!parse_settings(get.body, remote) || !strong_tag(get.tag)) return SyncResult::invalid;
        if (!upload) {
            if (!store.save(remote)) return SyncResult::storage;
            return keep(get) ? SyncResult::ok : SyncResult::storage;
        }
        if (settings_json(remote) == local) return keep(get) ? SyncResult::ok : SyncResult::storage;
        if (tag != get.tag) return conflict(remote);
    } else if (get.status != 404 || !upload) {
        return SyncResult::network;
    } else if (!tag.empty()) {
        return SyncResult::conflict;
    }
    DavReply put = request(&local, get.status == 404 ? "*" : get.tag);
    if (put.status != 200 && put.status != 201 && put.status != 204 && put.status != 412)
        return SyncResult::network;
    DavReply verify = fetch();
    if (verify.status != 200) return SyncResult::network;
    if (!strong_tag(verify.tag) || !parse_settings(verify.body, remote)) return SyncResult::invalid;
    if (put.status == 412 || settings_json(remote) != local) return conflict(remote);
    return keep(verify) ? SyncResult::ok : SyncResult::storage;
}
#endif
