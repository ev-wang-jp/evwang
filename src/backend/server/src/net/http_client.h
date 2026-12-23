#ifndef EVWANG_NET_HTTP_CLIENT_H
#define EVWANG_NET_HTTP_CLIENT_H

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace evwang::net {

// 出站 HTTP(S) 响应（整包缓冲结果）
struct HttpResp {
    long status = 0;                              // 200/400/401/...（0 = 未拿到响应头）
    std::map<std::string, std::string> headers;   // 响应头（键小写）
    std::string body;                             // 实体缓冲（含流式路径，便于兜底）
    std::string error;                            // 连接级错误描述
    bool ok = false;                              // 是否成功读出响应头
};

using Header = std::pair<std::string, std::string>;
// 流式实体回调：收到一段原始实体字节。返回 false 表示调用方主动中止。
// 注意：data 内存仅在本次回调内有效，需即时转发/拷贝。
using DataCallback = std::function<bool(const char* data, size_t len)>;
// 响应头回调：收到状态码与头部（键小写）。返回 false 表示调用方主动中止。
using HeadCallback = std::function<bool(long status, const std::map<std::string, std::string>& headers)>;

// 发起一次 HTTP(S) 请求（同步，阻塞当前线程）。
//  - https 用 OpenSSL BIO，内网代理默认不定级校验证书（如需强校验可自行打开 verify）。
//  - onData 非空时按到达的数据段回调（AI/SSE 转发场景）；同时仍累积到 resp.body。
//  - 成功后 resp.ok == true。
HttpResp httpRequest(const std::string& method,
                     const std::string& url,
                     const std::vector<Header>& headers,
                     const std::string& body,
                     const DataCallback& onData,
                     long timeoutMs);

// 流式反向代理出站请求：读到响应头即回调 onHead（用于向客户端转发状态行/内容类型等），
// 实体按到达的分块回调用 onData 实时转发；noBuffer 为 true 时不累积原样响应体（省内存）。
// 同步阻塞。返回的 HttpResp 主要用 status/ok/error；body 在 noBuffer 下为空。
HttpResp httpRequestStream(const std::string& method,
                           const std::string& url,
                           const std::vector<Header>& headers,
                           const std::string& body,
                           const HeadCallback& onHead,
                           const DataCallback& onData,
                           long timeoutMs,
                           bool noBuffer);

}  // namespace evwang::net

#endif  // EVWANG_NET_HTTP_CLIENT_H