// diag.cpp —— M5 诊断事件总线实现
#include "diag.h"
#include <chrono>

namespace {

// 重入深度上限：防止订阅者在回调内无限再发事件
const unsigned kMaxReentrantDepth = 8;

// 当前墙钟毫秒；仅写入事件供调试查看，绝不参与决策
unsigned NowMs() {
    const std::chrono::system_clock::duration since_epoch =
        std::chrono::system_clock::now().time_since_epoch();
    return static_cast<unsigned>(
        std::chrono::duration_cast<std::chrono::milliseconds>(since_epoch).count());
}

} // namespace

Status DiagnosticBus::Subscribe(DiagnosticListener listener, void *ctx) {
    // Status 枚举已冻结，非法参数复用 InvalidStateRef 表示
    if (listener == nullptr) {
        return Status::InvalidStateRef;
    }
    listeners_.push_back(std::make_pair(listener, ctx));
    return Status::Ok;
}

Status DiagnosticBus::Unsubscribe(DiagnosticListener listener, void *ctx) {
    for (size_t i = 0; i < listeners_.size(); ++i) {
        if (listeners_[i].first == listener && listeners_[i].second == ctx) {
            listeners_.erase(listeners_.begin() + static_cast<std::ptrdiff_t>(i));
            return Status::Ok;
        }
    }
    return Status::InvalidStateRef;
}

void DiagnosticBus::Emit(const std::string &type,
                         const std::map<std::string, Value> &payload) {
    // 无订阅者或超过重入上限时直接丢弃，避免产生无意义的时间戳
    if (listeners_.empty() || depth_ >= kMaxReentrantDepth) {
        return;
    }
    ++depth_;
    DiagnosticEvent event;
    event.type = type;
    event.payload = payload;
    event.timestamp_ms = NowMs();
    for (size_t i = 0; i < listeners_.size(); ++i) {
        listeners_[i].first(event, listeners_[i].second);
    }
    --depth_;
}

size_t DiagnosticBus::ListenerCount() const {
    return listeners_.size();
}
