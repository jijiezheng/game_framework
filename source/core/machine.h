// machine.h —— M4 确定性状态机与运行循环：驱动剧本图前进、挂起与结算结局
#pragma once
#include "diag.h"
#include "graph.h"
#include "types.h"

#include <string>

// 表现层与核心之间的协议只有这三个入口：
//   StepUntilSuspendOrEnd —— 推进到挂起或结束
//   SubmitAdvance          —— 玩家读完台词后推进（仅 NeedAdvance 挂起态合法）
//   SubmitPlayerChoice     —— 玩家选择选项（仅 NeedChoice 挂起态合法）
// 非法调用返回 Kind::Error，并在 StepResult::status 里给出错误码

// 从当前节点推进，直到挂起等待玩家或结算结局
StepResult StepUntilSuspendOrEnd(Session &session);

// 玩家读完台词后沿 auto 边推进；挂起态不匹配时返回 Kind::Error
StepResult SubmitAdvance(Session &session);

// 玩家提交选项并沿该 choice 边推进；挂起态不匹配时返回 Kind::Error
StepResult SubmitPlayerChoice(Session &session, const std::string &edge_id);
