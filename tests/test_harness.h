// test_harness.h —— 极简测试框架：注册用例、记录断言失败
#pragma once
#include <cstdio>
#include <string>
#include <vector>

// 单个测试用例：名称 + 函数指针
struct TestCase {
    const char *name;
    void (*fn)();
};

// 全局用例表；函数内静态对象保证跨编译单元初始化顺序安全
inline std::vector<TestCase> &TestRegistry() {
    static std::vector<TestCase> registry;
    return registry;
}

// 全局断言失败计数，定义在 test_main.cpp
extern int g_failures;

// 注册器：静态对象构造时把用例加入全局表
struct TestRegistrar {
    TestRegistrar(const char *name, void (*fn)()) {
        TestCase item;
        item.name = name;
        item.fn = fn;
        TestRegistry().push_back(item);
    }
};

// 断言失败时打印位置与表达式，并累加失败计数
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("  [ASSERT] %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

// 定义测试函数并自动注册；用法：TEST(state_query_defaults) { ... }
#define TEST(name)                                           \
    static void name();                                      \
    static TestRegistrar registrar_##name(#name, name);      \
    static void name()
