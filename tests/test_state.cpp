// test_state.cpp —— M1 状态模型与原子变更器测试
#include "test_harness.h"
#include "core/state.h"
#include <map>
#include <set>
#include <string>

namespace {

// 构造各类标量值，避免测试中重复填写无关字段
Value ValueBool(bool v) {
    return Value(Value::Type::Bool, v, 0.0, std::string());
}

Value ValueNumber(double v) {
    return Value(Value::Type::Number, false, v, std::string());
}

Value ValueString(const std::string &v) {
    return Value(Value::Type::String, false, 0.0, v);
}

// 构造不带默认值的引用
StateRef Ref(const std::string &ns, const std::string &key) {
    StateRef ref;
    ref.ns = ns;
    ref.key = key;
    return ref;
}

// 构造带默认值的引用
StateRef RefWithDefault(const std::string &ns, const std::string &key, const Value &def) {
    StateRef ref = Ref(ns, key);
    ref.default_value = def;
    return ref;
}

// 构造一条变更指令
Effect Eff(const std::string &op, const std::string &key, const Value &value) {
    Effect effect;
    effect.op = op;
    effect.key = key;
    effect.value = value;
    return effect;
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

// 逐字段比较两个 State，用于验证不可变性
bool SameState(const State &a, const State &b) {
    return a.flags == b.flags &&
           a.collections == b.collections &&
           SameValueMap(a.variables, b.variables) &&
           SameValueMap(a.context, b.context);
}

} // namespace

TEST(state_query_defaults) {
    State state;
    Value out;

    // flag 缺省为 false
    CHECK(Query(state, Ref("flag", "seen"), out) == Status::Ok);
    CHECK(out.type == Value::Type::Bool);
    CHECK(out.b == false);

    // var 缺省使用 ref.default_value
    CHECK(Query(state, RefWithDefault("var", "affinity", ValueNumber(7)), out) == Status::Ok);
    CHECK(out.type == Value::Type::Number);
    CHECK(out.num == 7);

    // context 缺省为 Null
    CHECK(Query(state, Ref("context", "current_node_id"), out) == Status::Ok);
    CHECK(out.type == Value::Type::Null);

    // collection 缺省为空集，通过集合专用查询读取
    std::set<std::string> items;
    CHECK(Query(state, Ref("collection", "cg"), items) == Status::Ok);
    CHECK(items.empty());
    CHECK(state.collections.empty());

    // 已有值优先于默认值
    state.flags["seen"] = true;
    state.variables["affinity"] = ValueNumber(9);
    CHECK(Query(state, Ref("flag", "seen"), out) == Status::Ok);
    CHECK(out.b == true);
    CHECK(Query(state, RefWithDefault("var", "affinity", ValueNumber(7)), out) == Status::Ok);
    CHECK(out.num == 9);

    // 未知命名空间返回错误
    CHECK(Query(state, Ref("bogus", "k"), out) == Status::InvalidStateRef);
}

TEST(state_apply_does_not_mutate_input) {
    State state;
    state.variables["hp"] = ValueNumber(3);
    state.collections["items"].insert("potion");
    state.context["node"] = ValueString("n1");
    const State before = state;

    State out;
    CHECK(Apply(state, Eff("set_flag", "done", ValueBool(true)), out) == Status::Ok);
    CHECK(SameState(state, before));
    CHECK(state.flags.find("done") == state.flags.end());
    CHECK(out.flags.at("done") == true);

    State out2;
    CHECK(Apply(state, Eff("add_item", "items", ValueString("key")), out2) == Status::Ok);
    CHECK(SameState(state, before));
    CHECK(state.collections.at("items").size() == 1);
    CHECK(out2.collections.at("items").size() == 2);
    CHECK(out2.context.at("node").str == "n1");
}

TEST(state_set_flag_and_var_ops) {
    State out;

    CHECK(Apply(State(), Eff("set_flag", "flag_a", ValueBool(true)), out) == Status::Ok);
    CHECK(out.flags.at("flag_a") == true);

    CHECK(Apply(out, Eff("set_var", "hero", ValueString("Alice")), out) == Status::Ok);
    CHECK(out.variables.at("hero").type == Value::Type::String);
    CHECK(out.variables.at("hero").str == "Alice");

    CHECK(Apply(out, Eff("set_var", "score", ValueNumber(12)), out) == Status::Ok);
    CHECK(out.variables.at("score").type == Value::Type::Number);
    CHECK(out.variables.at("score").num == 12);

    CHECK(Apply(out, Eff("set_context", "current_node_id", ValueString("n2")), out) == Status::Ok);
    CHECK(out.context.at("current_node_id").str == "n2");

    // flag 只接受布尔值，数值不能被静默当作 true
    State bad_flag;
    CHECK(Apply(State(), Eff("set_flag", "flag_b", ValueNumber(1)), bad_flag) ==
          Status::TypeMismatch);
    CHECK(bad_flag.flags.empty());
}

TEST(state_add_var_accumulates) {
    State state;
    state.variables["affinity"] = ValueNumber(10);
    const Effect effect = Eff("add_var", "affinity", ValueNumber(5));

    State once;
    CHECK(ApplyAll(state, std::vector<Effect>(1, effect), once) == Status::Ok);
    CHECK(once.variables.at("affinity").num == 15);

    State twice;
    CHECK(ApplyAll(once, std::vector<Effect>(1, effect), twice) == Status::Ok);
    CHECK(twice.variables.at("affinity").num == 20);
    CHECK(state.variables.at("affinity").num == 10);

    // 变量不存在时以 0 为起点
    State fresh;
    CHECK(Apply(fresh, Eff("add_var", "new_var", ValueNumber(2)), fresh) == Status::Ok);
    CHECK(fresh.variables.at("new_var").type == Value::Type::Number);
    CHECK(fresh.variables.at("new_var").num == 2);
}

TEST(state_add_remove_item) {
    State state;
    const Effect add = Eff("add_item", "cg", ValueString("cg_01"));
    const Effect remove = Eff("remove_item", "cg", ValueString("cg_01"));

    State added;
    CHECK(Apply(state, add, added) == Status::Ok);
    CHECK(added.collections.at("cg").count("cg_01") == 1);

    // 重复添加保持幂等
    State added_again;
    CHECK(Apply(added, add, added_again) == Status::Ok);
    CHECK(added_again.collections.at("cg").size() == 1);

    State removed;
    CHECK(Apply(added_again, remove, removed) == Status::Ok);
    CHECK(removed.collections.at("cg").count("cg_01") == 0);

    // 重复删除同样幂等
    State removed_again;
    CHECK(Apply(removed, remove, removed_again) == Status::Ok);
    CHECK(SameState(removed, removed_again));

    // 删除不存在的集合不会凭空创建键
    State removed_absent;
    CHECK(Apply(State(), Eff("remove_item", "absent", ValueString("x")), removed_absent) ==
          Status::Ok);
    CHECK(removed_absent.collections.count("absent") == 0);

    // 集合元素必须是字符串
    State bad_item;
    CHECK(Apply(State(), Eff("add_item", "cg", ValueNumber(1)), bad_item) ==
          Status::TypeMismatch);
    CHECK(bad_item.collections.empty());
}

TEST(state_add_var_on_non_number_returns_error) {
    State state;
    state.variables["name"] = ValueString("Alice");
    const State before = state;

    State out = state;
    CHECK(Apply(state, Eff("add_var", "name", ValueNumber(1)), out) == Status::TypeMismatch);
    CHECK(SameState(out, before));
    CHECK(out.variables.at("name").type == Value::Type::String);
    CHECK(out.variables.at("name").str == "Alice");

    // 增量本身不是数值时同样拒绝
    State numeric;
    numeric.variables["score"] = ValueNumber(3);
    State out2 = numeric;
    CHECK(Apply(numeric, Eff("add_var", "score", ValueString("2")), out2) ==
          Status::TypeMismatch);
    CHECK(out2.variables.at("score").num == 3);
}

TEST(state_invalid_ref_returns_error) {
    State state;
    Value out;
    std::set<std::string> items;

    CHECK(Query(state, Ref("bogus", "k"), out) == Status::InvalidStateRef);
    CHECK(Query(state, Ref("bogus", "k"), items) == Status::InvalidStateRef);

    // 集合不是标量值，标量查询必须显式报错而不是返回误导性结果
    CHECK(Query(state, Ref("collection", "cg"), out) == Status::TypeMismatch);
}

TEST(state_unsupported_op_returns_error) {
    State state;
    state.flags["a"] = true;
    const State before = state;

    State out = state;
    CHECK(Apply(state, Eff("frobnicate", "a", ValueBool(false)), out) ==
          Status::UnsupportedEffect);
    CHECK(SameState(out, before));

    // ApplyAll 中任一指令失败则整体失败，不留下部分变更
    std::vector<Effect> effects;
    effects.push_back(Eff("set_flag", "b", ValueBool(true)));
    effects.push_back(Eff("frobnicate", "b", ValueBool(false)));
    State out2 = state;
    CHECK(ApplyAll(state, effects, out2) == Status::UnsupportedEffect);
    CHECK(SameState(out2, before));
    CHECK(out2.flags.count("b") == 0);
}

TEST(state_clone_is_deep) {
    State state;
    state.collections["items"].insert("a");
    state.variables["name"] = ValueString("orig");
    state.context["node"] = ValueString("n1");

    State clone = state;
    clone.collections["items"].insert("b");
    clone.variables["name"].str = "changed";
    clone.context["node"].str = "changed";

    CHECK(state.collections.at("items").size() == 1);
    CHECK(state.variables.at("name").str == "orig");
    CHECK(state.context.at("node").str == "n1");

    // Apply 返回的新 State 必须与原 State 完全独立
    State out;
    CHECK(Apply(state, Eff("add_item", "items", ValueString("c")), out) == Status::Ok);
    out.collections["items"].insert("d");
    CHECK(state.collections.at("items").size() == 1);
    CHECK(out.collections.at("items").size() == 3);
}
