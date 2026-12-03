// types.h —— 核心公共数据结构（M1 状态引擎与后续模块共用）
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

// 诊断事件的时间戳只用于记录与展示，绝不参与任何决策路径（见 diag.h）

// 统一错误码：核心不使用异常，所有失败都通过返回值上报
enum class Status {
    Ok,
    InvalidStateRef,
    UnsupportedEffect,
    TypeMismatch,
    InvalidGraph,
    UnknownGuardKind,
    NodeNotFound,
    RewindTargetNotFound,
    InvalidSessionState
};

// 标量值：用于 flag/var/context；集合是独立键空间，不放入 Value
struct Value {
    enum class Type { Null, Bool, Number, String };

    Type type;
    bool b;
    double num;
    std::string str;

    // 默认构造为 Null，避免字段未初始化
    Value() : type(Type::Null), b(false), num(0.0) {
    }

    // 显式四参数构造；各类型只读取对应字段
    Value(Type t, bool bv, double n, const std::string &s)
        : type(t), b(bv), num(n), str(s) {
    }
};

// 状态引用：ns 取值 "flag" | "var" | "collection" | "context"
struct StateRef {
    std::string ns;
    std::string key;
    Value default_value;
};

// 一条原子变更指令
struct Effect {
    std::string op;
    std::string key;
    Value value;
};

// 条件操作数：常量或状态引用二选一
struct Operand {
    bool is_ref;      // true 时读取 ref，否则使用 constant
    Value constant;
    StateRef ref;

    Operand() : is_ref(false) {
    }
};

// 比较运算符
enum class CompareOp { Eq, Ne, Lt, Le, Gt, Ge };

// 条件表达式节点：kind 取 "and"|"or"|"not"|"cmp"|"contains"
struct Guard {
    std::string id;
    std::string kind;
    std::vector<const Guard *> children; // and/or 的子节点；非拥有指针，生命周期由持有者保证
    Guard *child;                        // not 的子节点；为空表示无条件真
    StateRef left;               // cmp 左侧
    Operand right;               // cmp 右侧
    CompareOp cmp;
    StateRef collection;         // contains 的集合引用
    Operand item;                // contains 的待查元素

    Guard() : child(nullptr), cmp(CompareOp::Eq) {
    }
};

// 运行时状态：map/set 保证遍历顺序确定
struct State {
    std::map<std::string, bool> flags;
    std::map<std::string, Value> variables;
    std::map<std::string, std::set<std::string>> collections;
    std::map<std::string, Value> context;
};
