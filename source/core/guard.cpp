// guard.cpp —— M2 纯函数条件求值器实现
#include "guard.h"
#include "state.h"
#include <set>
#include <string>

namespace {

// 构造诊断 payload 中的布尔值
Value DiagBool(bool v) {
    return Value(Value::Type::Bool, v, 0.0, std::string());
}

// 构造诊断 payload 中的字符串值
Value DiagString(const std::string &v) {
    return Value(Value::Type::String, false, 0.0, v);
}

// 比较运算符的可读名称，仅用于诊断
const char *CompareOpName(CompareOp op) {
    switch (op) {
    case CompareOp::Eq:
        return "eq";
    case CompareOp::Ne:
        return "ne";
    case CompareOp::Lt:
        return "lt";
    case CompareOp::Le:
        return "le";
    case CompareOp::Gt:
        return "gt";
    case CompareOp::Ge:
        return "ge";
    }
    return "unknown";
}

// 发送组合/叶子节点的求值结果；reason 为空时不写入
void EmitResult(DiagnosticBus *diag, const Guard &guard, bool result,
                const char *reason = nullptr) {
    if (diag == nullptr) {
        return;
    }
    std::map<std::string, Value> payload;
    payload["guard_id"] = DiagString(guard.id);
    payload["result"] = DiagBool(result);
    if (reason != nullptr) {
        payload["reason"] = DiagString(reason);
    }
    diag->Emit("guard_evaluated", payload);
}

// 发送 cmp 节点的求值明细
void EmitCompare(DiagnosticBus *diag, const Guard &guard, const Value &lhs, const Value &rhs,
                 bool result) {
    if (diag == nullptr) {
        return;
    }
    std::map<std::string, Value> payload;
    payload["guard_id"] = DiagString(guard.id);
    payload["lhs"] = lhs;
    payload["op"] = DiagString(CompareOpName(guard.cmp));
    payload["rhs"] = rhs;
    payload["result"] = DiagBool(result);
    diag->Emit("guard_evaluated", payload);
}

// 解析操作数：常量直接返回，引用通过只读查询读取
Status ResolveOperand(const Operand &operand, const State &state, Value &out) {
    if (!operand.is_ref) {
        out = operand.constant;
        return Status::Ok;
    }
    return Query(state, operand.ref, out);
}

// 比较两个值：数值支持全部运算符，字符串与布尔只支持相等/不等，其余固定 false
bool CompareValues(const Value &lhs, CompareOp op, const Value &rhs) {
    if (lhs.type == Value::Type::Number && rhs.type == Value::Type::Number) {
        switch (op) {
        case CompareOp::Eq:
            return lhs.num == rhs.num;
        case CompareOp::Ne:
            return lhs.num != rhs.num;
        case CompareOp::Lt:
            return lhs.num < rhs.num;
        case CompareOp::Le:
            return lhs.num <= rhs.num;
        case CompareOp::Gt:
            return lhs.num > rhs.num;
        case CompareOp::Ge:
            return lhs.num >= rhs.num;
        }
    }
    if (lhs.type == Value::Type::Bool && rhs.type == Value::Type::Bool) {
        if (op == CompareOp::Eq) {
            return lhs.b == rhs.b;
        }
        if (op == CompareOp::Ne) {
            return lhs.b != rhs.b;
        }
    }
    if (lhs.type == Value::Type::String && rhs.type == Value::Type::String) {
        if (op == CompareOp::Eq) {
            return lhs.str == rhs.str;
        }
        if (op == CompareOp::Ne) {
            return lhs.str != rhs.str;
        }
    }
    return false;
}

// and：按序求值，遇到 false 立即短路
Status EvaluateAnd(const Guard &guard, const State &state, bool &out, DiagnosticBus *diag) {
    for (size_t i = 0; i < guard.children.size(); ++i) {
        bool child_result = false;
        const Status status = EvaluateGuard(guard.children[i], state, child_result, diag);
        if (status != Status::Ok) {
            return status;
        }
        if (!child_result) {
            out = false;
            EmitResult(diag, guard, false, "and_short_circuit");
            return Status::Ok;
        }
    }
    out = true;
    EmitResult(diag, guard, true);
    return Status::Ok;
}

// or：按序求值，遇到 true 立即短路
Status EvaluateOr(const Guard &guard, const State &state, bool &out, DiagnosticBus *diag) {
    for (size_t i = 0; i < guard.children.size(); ++i) {
        bool child_result = false;
        const Status status = EvaluateGuard(guard.children[i], state, child_result, diag);
        if (status != Status::Ok) {
            return status;
        }
        if (child_result) {
            out = true;
            EmitResult(diag, guard, true, "or_short_circuit");
            return Status::Ok;
        }
    }
    out = false;
    EmitResult(diag, guard, false);
    return Status::Ok;
}

// not：对子节点结果取反；子节点为空时按无条件真处理
Status EvaluateNot(const Guard &guard, const State &state, bool &out, DiagnosticBus *diag) {
    bool child_result = false;
    const Status status = EvaluateGuard(guard.child, state, child_result, diag);
    if (status != Status::Ok) {
        return status;
    }
    out = !child_result;
    EmitResult(diag, guard, out);
    return Status::Ok;
}

// cmp：读取左侧并解析右侧后比较
Status EvaluateCmp(const Guard &guard, const State &state, bool &out, DiagnosticBus *diag) {
    Value lhs;
    Status status = Query(state, guard.left, lhs);
    if (status != Status::Ok) {
        return status;
    }
    Value rhs;
    status = ResolveOperand(guard.right, state, rhs);
    if (status != Status::Ok) {
        return status;
    }
    out = CompareValues(lhs, guard.cmp, rhs);
    EmitCompare(diag, guard, lhs, rhs, out);
    return Status::Ok;
}

// contains：用集合专用查询读取集合，再判断元素是否存在
Status EvaluateContains(const Guard &guard, const State &state, bool &out, DiagnosticBus *diag) {
    std::set<std::string> items;
    Status status = Query(state, guard.collection, items);
    if (status != Status::Ok) {
        return status;
    }
    Value item;
    status = ResolveOperand(guard.item, state, item);
    if (status != Status::Ok) {
        return status;
    }
    // 集合元素只可能是字符串，非字符串元素一定不在集合中
    out = item.type == Value::Type::String && items.count(item.str) == 1;
    EmitResult(diag, guard, out);
    return Status::Ok;
}

} // namespace

Status EvaluateGuard(const Guard *guard, const State &state, bool &out, DiagnosticBus *diag) {
    if (guard == nullptr) {
        out = true;
        return Status::Ok;
    }
    if (guard->kind == "and") {
        return EvaluateAnd(*guard, state, out, diag);
    }
    if (guard->kind == "or") {
        return EvaluateOr(*guard, state, out, diag);
    }
    if (guard->kind == "not") {
        return EvaluateNot(*guard, state, out, diag);
    }
    if (guard->kind == "cmp") {
        return EvaluateCmp(*guard, state, out, diag);
    }
    if (guard->kind == "contains") {
        return EvaluateContains(*guard, state, out, diag);
    }
    return Status::UnknownGuardKind;
}
