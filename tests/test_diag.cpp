// test_diag.cpp —— M5 诊断事件总线测试
#include "test_harness.h"
#include "core/diag.h"
#include <map>
#include <string>

namespace {

// 记录型订阅者上下文：保存收到的次数与最近一次事件内容
struct Recorder {
    int calls;
    std::string last_type;
    std::map<std::string, Value> last_payload;

    Recorder() : calls(0) {
    }
};

// 复制事件内容，便于事件分发结束后继续断言
void RecordListener(const DiagnosticEvent &event, void *ctx) {
    Recorder *recorder = static_cast<Recorder *>(ctx);
    ++recorder->calls;
    recorder->last_type = event.type;
    recorder->last_payload = event.payload;
}

// 重入订阅者上下文：持有总线，在回调内再次 Emit
struct ReentrantCtx {
    DiagnosticBus *bus;
    int calls;

    ReentrantCtx() : bus(nullptr), calls(0) {
    }
};

// 每收到一次事件就立即再发一次，直到深度上限截断
void ReentrantListener(const DiagnosticEvent &, void *ctx) {
    ReentrantCtx *state = static_cast<ReentrantCtx *>(ctx);
    ++state->calls;
    if (state->calls < 1000) {
        state->bus->Emit("reentrant", std::map<std::string, Value>());
    }
}

// 构造字符串值
Value StringValue(const std::string &v) {
    return Value(Value::Type::String, false, 0.0, v);
}

// 构造数值
Value NumberValue(double v) {
    return Value(Value::Type::Number, false, v, std::string());
}

} // namespace

TEST(diag_subscribers_receive_events) {
    DiagnosticBus bus;
    Recorder first;
    Recorder second;

    // 空监听者不是合法订阅，必须在入口拒绝，且不改变订阅列表
    CHECK(bus.Subscribe(nullptr, nullptr) == Status::InvalidStateRef);
    CHECK(bus.ListenerCount() == 0);

    CHECK(bus.Subscribe(RecordListener, &first) == Status::Ok);
    CHECK(bus.Subscribe(RecordListener, &second) == Status::Ok);
    CHECK(bus.ListenerCount() == 2);

    std::map<std::string, Value> payload;
    payload["node"] = StringValue("n1");
    payload["score"] = NumberValue(3);
    bus.Emit("node_entered", payload);

    // 两个订阅者都必须收到同一条事件
    CHECK(first.calls == 1);
    CHECK(second.calls == 1);
    CHECK(first.last_type == "node_entered");
    CHECK(second.last_type == "node_entered");

    // payload 必须原样传递，类型与取值都不能被改写
    CHECK(first.last_payload["node"].type == Value::Type::String);
    CHECK(first.last_payload["node"].str == "n1");
    CHECK(first.last_payload["score"].type == Value::Type::Number);
    CHECK(first.last_payload["score"].num == 3);
    CHECK(second.last_payload["node"].str == "n1");
}

TEST(diag_no_subscribers_no_crash) {
    DiagnosticBus bus;
    CHECK(bus.ListenerCount() == 0);

    std::map<std::string, Value> payload;
    payload["key"] = NumberValue(1);

    // 无订阅者时 Emit 必须安全返回，且不产生副作用
    bus.Emit("guard_evaluated", payload);
    bus.Emit("node_entered", std::map<std::string, Value>());
    CHECK(bus.ListenerCount() == 0);
}

TEST(diag_reentrant_emit_stops_at_depth_limit) {
    DiagnosticBus bus;
    ReentrantCtx ctx;
    ctx.bus = &bus;
    CHECK(bus.Subscribe(ReentrantListener, &ctx) == Status::Ok);

    bus.Emit("node_entered", std::map<std::string, Value>());

    // 深度上限为 8：外层 1 次 + 嵌套 7 次
    CHECK(ctx.calls <= 8);
    CHECK(ctx.calls == 8);

    // 外层返回后深度必须复位，否则后续诊断会被永久丢弃
    bus.Emit("node_entered", std::map<std::string, Value>());
    CHECK(ctx.calls == 16);
}

TEST(diag_unsubscribe_stops_delivery) {
    DiagnosticBus bus;
    Recorder first;
    Recorder second;
    CHECK(bus.Subscribe(RecordListener, &first) == Status::Ok);
    CHECK(bus.Subscribe(RecordListener, &second) == Status::Ok);
    CHECK(bus.ListenerCount() == 2);

    CHECK(bus.Unsubscribe(RecordListener, &first) == Status::Ok);
    CHECK(bus.ListenerCount() == 1);
    // 重复退订不是合法操作，必须显式报错
    CHECK(bus.Unsubscribe(RecordListener, &first) == Status::InvalidStateRef);

    bus.Emit("node_entered", std::map<std::string, Value>());
    // 已退订者不再收到事件，其余订阅者不受影响
    CHECK(first.calls == 0);
    CHECK(second.calls == 1);
}
