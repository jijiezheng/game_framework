// state.h —— 状态查询与原子变更接口
#pragma once
#include "types.h"
#include <set>
#include <string>

// 标量查询：支持 flag/var/context；collection 请使用集合专用重载
Status Query(const State &state, const StateRef &ref, Value &out);

// 集合查询：仅支持 collection 命名空间；缺失键返回空集
Status Query(const State &state, const StateRef &ref, std::set<std::string> &out);

// 原子变更：失败时 out 保持入参不变
Status Apply(const State &state, const Effect &effect, State &out);

// 顺序应用全部变更；任一失败则整体失败，out 保持入参不变
Status ApplyAll(const State &state, const std::vector<Effect> &effects, State &out);
