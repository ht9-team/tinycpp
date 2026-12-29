#include "webdav.h"
#include <curl/curl.h>
#include <cstring>
#include <cstdlib>

static size_t receive(char *data, size_t size, size_t count, void *context) {
    auto &out = *static_cast<std::string *>(context);
    size_t n = size * count;
    if (n > 4096 - out.size()) return 0;
    out.append(data, n);
    return n;
}
static size_t header(char *data, size_t size, size_t count, void *context) {
    size_t n = size * count;
    if (n > 5 && !strncasecmp(data, "etag:", 5)) {
        auto &tag = *static_cast<std::string *>(context);
        size_t start = 5, end = n;
        while (start < end && (data[start] == ' ' || data[start] == '\t')) ++start;
        while (end > start && strchr("\r\n \t", data[end-1])) --end;
        if (!tag.empty() || end - start > 256) return 0;
        tag.assign(data + start, end - start);
    }
    return n;
}

SyncResult dav_linux(const SettingsStore &store, const std::string &url, bool upload) {
    if (curl_global_init(CURL_GLOBAL_DEFAULT)) return SyncResult::network;
    auto request = [&](const std::string *body, const std::string &tag) {
        DavReply reply;
        CURL *c = curl_easy_init();
        if (!c) return reply;
        curl_slist *headers = nullptr;
        curl_easy_setopt(c, CURLOPT_URL, url.c_str());
        curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "https");
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 25L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &reply.body);
        curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, header);
        curl_easy_setopt(c, CURLOPT_HEADERDATA, &reply.tag);
        if (const char *ca = getenv("TCPP_DAV_CA")) curl_easy_setopt(c, CURLOPT_CAINFO, ca);
        if (const char *user = getenv("TCPP_DAV_USER")) {
            curl_easy_setopt(c, CURLOPT_USERNAME, user);
            curl_easy_setopt(c, CURLOPT_PASSWORD, getenv("TCPP_DAV_PASSWORD"));
        }
        if (body) {
            std::string condition = tag == "*" ? "If-None-Match: *" : "If-Match: " + tag;
            headers = curl_slist_append(nullptr, condition.c_str());
            curl_slist *both = headers ? curl_slist_append(headers, "Content-Type: application/json") : nullptr;
            if (!both || curl_easy_setopt(c, CURLOPT_HTTPHEADER, both) ||
                curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, "PUT") ||
                curl_easy_setopt(c, CURLOPT_POSTFIELDS, body->c_str())) {
                curl_easy_cleanup(c);
                curl_slist_free_all(headers);
                return reply;
            }
        }
        long code = 0;
        if (curl_easy_perform(c) == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
        reply.status = (int)code;
        curl_easy_cleanup(c);
        curl_slist_free_all(headers);
        return reply;
    };
    SyncResult result = sync_settings(store, url, upload, request);
    curl_global_cleanup();
    return result;
}
