// guard.h —— M2 纯函数条件求值器：逻辑组合与原子条件的只读求值
#pragma once
#include "diag.h"
#include "types.h"

// 求值条件树；guard 为空表示无条件真。
// 强制纯函数：只读 state，不读时钟/随机源；diag 非空时仅追加诊断事件。
// 失败时通过 Status 上报，out 不被写入。
Status EvaluateGuard(const Guard *guard, const State &state, bool &out, DiagnosticBus *diag);
