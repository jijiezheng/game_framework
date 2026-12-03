// test_guard.cpp —— M2 纯函数条件求值器测试
#include "test_harness.h"
#include "core/diag.h"
#include "core/guard.h"
#include "core/state.h"
#include <map>
#include <set>
#include <string>

namespace {

// 构造数值，避免测试中重复填写无关字段
Value NumberValue(double v) {
    return Value(Value::Type::Number, false, v, std::string());
}

Value StringValue(const std::string &v) {
    return Value(Value::Type::String, false, 0.0, v);
}

Value BoolValue(bool v) {
    return Value(Value::Type::Bool, v, 0.0, std::string());
}

// 构造不带默认值的引用
StateRef Ref(const std::string &ns, const std::string &key) {
    StateRef ref;
    ref.ns = ns;
    ref.key = key;
    return ref;
}

// 构造常量操作数
Operand ConstOperand(const Value &value) {
    Operand operand;
    operand.is_ref = false;
    operand.constant = value;
    return operand;
}

// 构造引用操作数
Operand RefOperand(const StateRef &ref) {
    Operand operand;
    operand.is_ref = true;
    operand.ref = ref;
    return operand;
}

// 构造 cmp 节点
Guard CmpGuard(const std::string &id, const StateRef &left, CompareOp cmp,
               const Operand &right) {
    Guard guard;
    guard.id = id;
    guard.kind = "cmp";
    guard.left = left;
    guard.cmp = cmp;
    guard.right = right;
    return guard;
}

// 构造 contains 节点
Guard ContainsGuard(const std::string &id, const StateRef &collection, const Operand &item) {
    Guard guard;
    guard.id = id;
    guard.kind = "contains";
    guard.collection = collection;
    guard.item = item;
    return guard;
}

// 构造双子节点逻辑节点；子节点由调用方保证生命周期
Guard BinaryGuard(const std::string &id, const std::string &kind, const Guard *a, const Guard *b) {
    Guard guard;
    guard.id = id;
    guard.kind = kind;
    guard.children.push_back(a);
    guard.children.push_back(b);
    return guard;
}

// 构造 not 节点；child 由调用方保证生命周期
Guard NotGuard(const std::string &id, Guard *child) {
    Guard guard;
    guard.id = id;
    guard.kind = "not";
    guard.child = child;
    return guard;
}

// 记录型订阅者上下文：只统计事件次数
struct Counter {
    int calls;

    Counter() : calls(0) {
    }
};

// 统计收到的诊断事件数量
void CountListener(const DiagnosticEvent &, void *ctx) {
    Counter *counter = static_cast<Counter *>(ctx);
    ++counter->calls;
}

// 逐字段比较两个 Value，避免依赖未定义的 operator==
bool SameValue(const Value &a, const Value &b) {
    if (a.type != b.type) {
        return false;
    }
    switch (a.type) {
    case Value::Type::Null:
        return true;
    case Value::Type::Bool:
        return a.b == b.b;
    case Value::Type::Number:
        return a.num == b.num;
    case Value::Type::String:
        return a.str == b.str;
    }
    return false;
}

// 逐键比较两个变量/上下文映射
bool SameValueMap(const std::map<std::string, Value> &a,
                  const std::map<std::string, Value> &b) {
    if (a.size() != b.size()) {
        return false;
    }
    std::map<std::string, Value>::const_iterator ia = a.begin();
    std::map<std::string, Value>::const_iterator ib = b.begin();
    for (; ia != a.end(); ++ia, ++ib) {
        if (ia->first != ib->first || !SameValue(ia->second, ib->second)) {
            return false;
        }
    }
    return true;
}

// 逐字段比较两个 State，用于验证求值无副作用
bool SameState(const State &a, const State &b) {
    return a.flags == b.flags &&
           a.collections == b.collections &&
           SameValueMap(a.variables, b.variables) &&
           SameValueMap(a.context, b.context);
}

} // namespace

TEST(guard_null_is_true) {
    State state;
    bool out = false;

    // 空指针表示无条件可用
    CHECK(EvaluateGuard(nullptr, state, out, nullptr) == Status::Ok);
    CHECK(out == true);
}

TEST(guard_and_or_short_circuit) {
    State state;
    state.variables["hp"] = NumberValue(5);

    const Guard t1 = CmpGuard("t1", Ref("var", "hp"), CompareOp::Ge, ConstOperand(NumberValue(1)));
    const Guard t2 = CmpGuard("t2", Ref("var", "hp"), CompareOp::Le, ConstOperand(NumberValue(10)));
    const Guard f1 = CmpGuard("f1", Ref("var", "hp"), CompareOp::Lt, ConstOperand(NumberValue(0)));

    // 未知 kind 的子节点一旦被求值就会报错，可据此断言短路生效
    Guard bad;
    bad.id = "never";
    bad.kind = "bogus";

    DiagnosticBus bus;
    Counter counter;
    CHECK(bus.Subscribe(CountListener, &counter) == Status::Ok);

    // and 全真：两个子节点 + 自身各一条诊断
    bool out = false;
    const Guard and_all = BinaryGuard("and_all", "and", &t1, &t2);
    CHECK(EvaluateGuard(&and_all, state, out, &bus) == Status::Ok);
    CHECK(out == true);
    CHECK(counter.calls == 3);

    // and 遇 false 立即返回，第二个子节点不得被求值
    counter.calls = 0;
    out = true;
    const Guard and_short = BinaryGuard("and_short", "and", &f1, &bad);
    CHECK(EvaluateGuard(&and_short, state, out, &bus) == Status::Ok);
    CHECK(out == false);
    CHECK(counter.calls == 2);

    // or 遇 true 立即返回，第二个子节点不得被求值
    counter.calls = 0;
    out = false;
    const Guard or_short = BinaryGuard("or_short", "or", &t1, &bad);
    CHECK(EvaluateGuard(&or_short, state, out, &bus) == Status::Ok);
    CHECK(out == true);
    CHECK(counter.calls == 2);

    // or 全假：两个子节点 + 自身各一条诊断
    counter.calls = 0;
    out = true;
    const Guard or_all = BinaryGuard("or_all", "or", &f1, &f1);
    CHECK(EvaluateGuard(&or_all, state, out, &bus) == Status::Ok);
    CHECK(out == false);
    CHECK(counter.calls == 3);
}

TEST(guard_not_inverts) {
    State state;
    state.variables["hp"] = NumberValue(10);
    Guard inner =
        CmpGuard("inner", Ref("var", "hp"), CompareOp::Ge, ConstOperand(NumberValue(5)));
    const Guard neg = NotGuard("neg", &inner);

    bool out = false;
    CHECK(EvaluateGuard(&neg, state, out, nullptr) == Status::Ok);
    CHECK(out == false);

    state.variables["hp"] = NumberValue(1);
    out = true;
    CHECK(EvaluateGuard(&neg, state, out, nullptr) == Status::Ok);
    CHECK(out == true);

    // 空子节点按无条件真处理，取反后为假
    const Guard neg_null = NotGuard("neg_null", nullptr);
    out = true;
    CHECK(EvaluateGuard(&neg_null, state, out, nullptr) == Status::Ok);
    CHECK(out == false);
}

TEST(guard_cmp_numeric_and_string) {
    State state;
    state.variables["affinity"] = NumberValue(10);
    state.variables["other"] = NumberValue(7);
    state.variables["hero"] = StringValue("Alice");

    bool out = false;
    const StateRef affinity = Ref("var", "affinity");

    // 数值按运算符比较
    const Guard n_eq = CmpGuard("n_eq", affinity, CompareOp::Eq, ConstOperand(NumberValue(10)));
    const Guard n_ne = CmpGuard("n_ne", affinity, CompareOp::Ne, ConstOperand(NumberValue(10)));
    const Guard n_lt = CmpGuard("n_lt", affinity, CompareOp::Lt, ConstOperand(NumberValue(11)));
    const Guard n_le = CmpGuard("n_le", affinity, CompareOp::Le, ConstOperand(NumberValue(10)));
    const Guard n_gt = CmpGuard("n_gt", affinity, CompareOp::Gt, ConstOperand(NumberValue(10)));
    const Guard n_ge = CmpGuard("n_ge", affinity, CompareOp::Ge, ConstOperand(NumberValue(9)));

    CHECK(EvaluateGuard(&n_eq, state, out, nullptr) == Status::Ok);
    CHECK(out == true);
    CHECK(EvaluateGuard(&n_ne, state, out, nullptr) == Status::Ok);
    CHECK(out == false);
    CHECK(EvaluateGuard(&n_lt, state, out, nullptr) == Status::Ok);
    CHECK(out == true);
    CHECK(EvaluateGuard(&n_le, state, out, nullptr) == Status::Ok);
    CHECK(out == true);
    CHECK(EvaluateGuard(&n_gt, state, out, nullptr) == Status::Ok);
    CHECK(out == false);
    CHECK(EvaluateGuard(&n_ge, state, out, nullptr) == Status::Ok);
    CHECK(out == true);

    // 右侧可以是另一个 StateRef
    const Guard n_ref =
        CmpGuard("n_ref", affinity, CompareOp::Ge, RefOperand(Ref("var", "other")));
    CHECK(EvaluateGuard(&n_ref, state, out, nullptr) == Status::Ok);
    CHECK(out == true);

    // 字符串只支持相等/不等
    const StateRef hero = Ref("var", "hero");
    const Guard s_eq = CmpGuard("s_eq", hero, CompareOp::Eq, ConstOperand(StringValue("Alice")));
    const Guard s_ne = CmpGuard("s_ne", hero, CompareOp::Ne, ConstOperand(StringValue("Bob")));
    const Guard s_eq2 = CmpGuard("s_eq2", hero, CompareOp::Eq, ConstOperand(StringValue("alice")));

    CHECK(EvaluateGuard(&s_eq, state, out, nullptr) == Status::Ok);
    CHECK(out == true);
    CHECK(EvaluateGuard(&s_ne, state, out, nullptr) == Status::Ok);
    CHECK(out == true);
    CHECK(EvaluateGuard(&s_eq2, state, out, nullptr) == Status::Ok);
    CHECK(out == false);
}

TEST(guard_cmp_bool_flag) {
    State state;
    state.flags["seen"] = true;
    bool out = false;

    const Guard eq_true =
        CmpGuard("flag_eq", Ref("flag", "seen"), CompareOp::Eq, ConstOperand(BoolValue(true)));
    const Guard ne_true =
        CmpGuard("flag_ne", Ref("flag", "seen"), CompareOp::Ne, ConstOperand(BoolValue(true)));

    // 同类型 Bool 支持相等/不等
    CHECK(EvaluateGuard(&eq_true, state, out, nullptr) == Status::Ok);
    CHECK(out == true);
    CHECK(EvaluateGuard(&ne_true, state, out, nullptr) == Status::Ok);
    CHECK(out == false);

    // 未设置的 flag 默认为 false
    const Guard eq_missing = CmpGuard("flag_missing", Ref("flag", "absent"), CompareOp::Eq,
                                      ConstOperand(BoolValue(true)));
    CHECK(EvaluateGuard(&eq_missing, state, out, nullptr) == Status::Ok);
    CHECK(out == false);

    // Bool 与 Number 跨类型比较固定 false
    const Guard bool_vs_number =
        CmpGuard("flag_num", Ref("flag", "seen"), CompareOp::Eq, ConstOperand(NumberValue(1)));
    out = true;
    CHECK(EvaluateGuard(&bool_vs_number, state, out, nullptr) == Status::Ok);
    CHECK(out == false);
}

TEST(guard_cmp_type_mismatch_is_deterministic) {
    State state;
    state.variables["affinity"] = NumberValue(10);
    state.variables["hero"] = StringValue("Alice");

    // 数值与字符串比较：固定 false，且多次调用结果一致
    const Guard number_vs_string =
        CmpGuard("mismatch1", Ref("var", "affinity"), CompareOp::Eq, ConstOperand(StringValue("10")));
    const Guard string_vs_number =
        CmpGuard("mismatch2", Ref("var", "hero"), CompareOp::Ge, ConstOperand(NumberValue(1)));

    for (int i = 0; i < 3; ++i) {
        bool out = true;
        CHECK(EvaluateGuard(&number_vs_string, state, out, nullptr) == Status::Ok);
        CHECK(out == false);
        out = true;
        CHECK(EvaluateGuard(&string_vs_number, state, out, nullptr) == Status::Ok);
        CHECK(out == false);
    }
}

TEST(guard_contains_collection) {
    State state;
    state.collections["cg"].insert("cg_01");
    state.collections["cg"].insert("cg_02");
    state.variables["wanted"] = StringValue("cg_02");
    const StateRef cg = Ref("collection", "cg");

    bool out = false;

    // 常量 item
    const Guard c1 = ContainsGuard("c1", cg, ConstOperand(StringValue("cg_01")));
    const Guard c2 = ContainsGuard("c2", cg, ConstOperand(StringValue("cg_99")));
    const Guard c3 = ContainsGuard("c3", cg, RefOperand(Ref("var", "wanted")));
    const Guard c4 =
        ContainsGuard("c4", Ref("collection", "absent"), ConstOperand(StringValue("x")));

    CHECK(EvaluateGuard(&c1, state, out, nullptr) == Status::Ok);
    CHECK(out == true);
    CHECK(EvaluateGuard(&c2, state, out, nullptr) == Status::Ok);
    CHECK(out == false);

    // StateRef item
    CHECK(EvaluateGuard(&c3, state, out, nullptr) == Status::Ok);
    CHECK(out == true);

    // 不存在的集合视为空集
    CHECK(EvaluateGuard(&c4, state, out, nullptr) == Status::Ok);
    CHECK(out == false);

    // 非字符串元素不可能命中字符串集合
    state.variables["num"] = NumberValue(1);
    const Guard c5 = ContainsGuard("c5", cg, RefOperand(Ref("var", "num")));
    out = true;
    CHECK(EvaluateGuard(&c5, state, out, nullptr) == Status::Ok);
    CHECK(out == false);
}

TEST(guard_eval_is_pure) {
    State state;
    state.flags["seen"] = true;
    state.variables["affinity"] = NumberValue(10);
    state.variables["hero"] = StringValue("Alice");
    state.collections["cg"].insert("cg_01");
    state.context["node"] = StringValue("n1");
    const State before = state;

    // and(cmp, or(cmp, contains))
    const Guard var_cmp =
        CmpGuard("var_cmp", Ref("var", "affinity"), CompareOp::Ge, ConstOperand(NumberValue(10)));
    const Guard var_false =
        CmpGuard("var_false", Ref("var", "affinity"), CompareOp::Lt, ConstOperand(NumberValue(0)));
    const Guard contains =
        ContainsGuard("contains", Ref("collection", "cg"), ConstOperand(StringValue("cg_01")));
    const Guard any = BinaryGuard("any", "or", &var_false, &contains);
    const Guard root = BinaryGuard("root", "and", &var_cmp, &any);

    DiagnosticBus bus;
    Counter counter;
    CHECK(bus.Subscribe(CountListener, &counter) == Status::Ok);

    // 连续 3 次结果相同，且求值前后 State 逐字段相等
    for (int i = 0; i < 3; ++i) {
        bool out = false;
        CHECK(EvaluateGuard(&root, state, out, &bus) == Status::Ok);
        CHECK(out == true);
        CHECK(SameState(state, before));
    }
    CHECK(counter.calls > 0);
}

TEST(guard_unknown_kind_returns_error) {
    Guard unknown;
    unknown.id = "u1";
    unknown.kind = "xor";

    bool out = false;
    CHECK(EvaluateGuard(&unknown, State(), out, nullptr) == Status::UnknownGuardKind);

    // 嵌套在组合节点中的未知 kind 同样必须向上传播错误
    State state;
    state.variables["hp"] = NumberValue(5);
    const Guard t1 =
        CmpGuard("t1", Ref("var", "hp"), CompareOp::Ge, ConstOperand(NumberValue(1)));
    const Guard nested = BinaryGuard("nested", "and", &t1, &unknown);
    out = false;
    CHECK(EvaluateGuard(&nested, state, out, nullptr) == Status::UnknownGuardKind);
}

TEST(guard_bad_ref_propagates_error) {
    State state;
    bool out = false;

    // 左侧非法命名空间
    const Guard bad_left =
        CmpGuard("bad_left", Ref("bogus", "k"), CompareOp::Eq, ConstOperand(NumberValue(1)));
    CHECK(EvaluateGuard(&bad_left, state, out, nullptr) == Status::InvalidStateRef);

    // 右侧操作数引用非法命名空间
    const Guard bad_right =
        CmpGuard("bad_right", Ref("var", "hp"), CompareOp::Eq, RefOperand(Ref("bogus", "k")));
    CHECK(EvaluateGuard(&bad_right, state, out, nullptr) == Status::InvalidStateRef);

    // contains 的集合引用必须指向 collection 命名空间
    const Guard bad_collection =
        ContainsGuard("bad_collection", Ref("flag", "seen"), ConstOperand(StringValue("x")));
    CHECK(EvaluateGuard(&bad_collection, state, out, nullptr) == Status::InvalidStateRef);
}
