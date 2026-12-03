// state.cpp —— M1 状态查询与原子变更实现
#include "state.h"

namespace {

// 判断值是否为数值
bool IsNumber(const Value &value) {
    return value.type == Value::Type::Number;
}

// set_flag：只接受布尔值
Status ApplySetFlag(State &next, const Effect &effect) {
    if (effect.value.type != Value::Type::Bool) {
        return Status::TypeMismatch;
    }
    next.flags[effect.key] = effect.value.b;
    return Status::Ok;
}

// add_var：缺省从 0 开始，原值与增量都必须是数值
Status ApplyAddVar(State &next, const Effect &effect) {
    if (!IsNumber(effect.value)) {
        return Status::TypeMismatch;
    }
    double base = 0.0;
    std::map<std::string, Value>::const_iterator it = next.variables.find(effect.key);
    if (it != next.variables.end()) {
        if (!IsNumber(it->second)) {
            return Status::TypeMismatch;
        }
        base = it->second.num;
    }
    next.variables[effect.key] =
        Value(Value::Type::Number, false, base + effect.value.num, std::string());
    return Status::Ok;
}

// add_item/remove_item：集合元素是字符串，操作保持幂等
Status ApplyCollectionOp(State &next, const Effect &effect, bool insert) {
    if (effect.value.type != Value::Type::String) {
        return Status::TypeMismatch;
    }
    if (insert) {
        next.collections[effect.key].insert(effect.value.str);
        return Status::Ok;
    }
    std::map<std::string, std::set<std::string>>::iterator it =
        next.collections.find(effect.key);
    if (it != next.collections.end()) {
        it->second.erase(effect.value.str);
    }
    return Status::Ok;
}

// 在副本上执行一条变更；未知 op 返回错误
Status ApplyInPlace(State &next, const Effect &effect) {
    if (effect.op == "set_flag") {
        return ApplySetFlag(next, effect);
    }
    if (effect.op == "set_var") {
        next.variables[effect.key] = effect.value;
        return Status::Ok;
    }
    if (effect.op == "add_var") {
        return ApplyAddVar(next, effect);
    }
    if (effect.op == "add_item") {
        return ApplyCollectionOp(next, effect, true);
    }
    if (effect.op == "remove_item") {
        return ApplyCollectionOp(next, effect, false);
    }
    if (effect.op == "set_context") {
        next.context[effect.key] = effect.value;
        return Status::Ok;
    }
    return Status::UnsupportedEffect;
}

} // namespace

Status Query(const State &state, const StateRef &ref, Value &out) {
    if (ref.ns == "flag") {
        const std::map<std::string, bool>::const_iterator it =
            state.flags.find(ref.key);
        const bool value = it != state.flags.end() && it->second;
        out = Value(Value::Type::Bool, value, 0.0, std::string());
        return Status::Ok;
    }
    if (ref.ns == "var") {
        const std::map<std::string, Value>::const_iterator it =
            state.variables.find(ref.key);
        out = it != state.variables.end() ? it->second : ref.default_value;
        return Status::Ok;
    }
    if (ref.ns == "context") {
        const std::map<std::string, Value>::const_iterator it =
            state.context.find(ref.key);
        out = it != state.context.end() ? it->second : Value();
        return Status::Ok;
    }
    if (ref.ns == "collection") {
        // 集合不是标量值，调用方应使用集合专用重载
        return Status::TypeMismatch;
    }
    return Status::InvalidStateRef;
}

Status Query(const State &state, const StateRef &ref, std::set<std::string> &out) {
    if (ref.ns != "collection") {
        return Status::InvalidStateRef;
    }
    const std::map<std::string, std::set<std::string>>::const_iterator it =
        state.collections.find(ref.key);
    if (it == state.collections.end()) {
        out.clear();
        return Status::Ok;
    }
    out = it->second;
    return Status::Ok;
}

Status Apply(const State &state, const Effect &effect, State &out) {
    State next = state;
    const Status status = ApplyInPlace(next, effect);
    if (status != Status::Ok) {
        return status;
    }
    out = next;
    return Status::Ok;
}

Status ApplyAll(const State &state, const std::vector<Effect> &effects, State &out) {
    State next = state;
    for (size_t i = 0; i < effects.size(); ++i) {
        const Status status = ApplyInPlace(next, effects[i]);
        if (status != Status::Ok) {
            return status;
        }
    }
    out = next;
    return Status::Ok;
}
