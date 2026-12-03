// diag.h —— M5 诊断事件总线：结构化诊断事件的最小可订阅实现
#pragma once
#include "types.h"
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

// 一条结构化诊断事件；timestamp_ms 只用于记录，不参与任何决策
struct DiagnosticEvent {
    std::string type;
    std::map<std::string, Value> payload;
    unsigned timestamp_ms;
};

// 订阅者：函数指针 + 调用方上下文；订阅者必须自行保证不抛异常
using DiagnosticListener = void (*)(const DiagnosticEvent &, void *);

// 诊断事件总线：同步分发事件，不介入状态机的任何决策
class DiagnosticBus {
  public:
    // 注册订阅者；空函数指针不是合法订阅，返回 Status::InvalidStateRef
    Status Subscribe(DiagnosticListener listener, void *ctx);

    // 解除订阅；未注册的组合返回 Status::InvalidStateRef
    // 订阅者销毁前必须退订，否则总线会回调到已销毁对象
    Status Unsubscribe(DiagnosticListener listener, void *ctx);

    // 同步分发事件；重入深度达到上限后丢弃更深层的事件
    void Emit(const std::string &type, const std::map<std::string, Value> &payload);

    // 当前已注册的订阅者数量
    size_t ListenerCount() const;

  private:
    std::vector<std::pair<DiagnosticListener, void *>> listeners_;
    unsigned depth_ = 0;
};
