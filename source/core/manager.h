// manager.h —— M6 存档、全局鉴赏与回溯管理器：槽位存档、全局状态合并、历史回溯
#pragma once
#include "diag.h"
#include "types.h"

#include <cstddef>
#include <map>
#include <set>
#include <string>

// 平台无关的存档后端：由平台层实现文件存储，测试用内存实现
// 约定：Load 在键不存在时返回 Status::NodeNotFound（Status 枚举已冻结，复用"不存在"语义），
//       其余非 Ok 状态一律视为真实错误，由调用方原样上报
//       Exists 用于在 Load 报 NodeNotFound 时二次确认：存在却读不出来说明是读取失败，
//       调用方必须报错而不是当作"无数据"覆盖写入
class SaveBackend {
  public:
    virtual ~SaveBackend() {}
    virtual Status Load(const std::string &key, std::string &out) = 0;
    virtual Status Save(const std::string &key, const std::string &data) = 0;
    virtual Status Exists(const std::string &key, bool &out) = 0;
};

// 全局状态：跨线累积的鉴赏与进度数据，持久化后对所有线路可见
struct GlobalState {
    std::set<std::string> unlocked_endings;  // 已解锁结局
    std::set<std::string> seen_cgs;           // 已见 CG：由表现层显式上报
    std::set<std::string> read_nodes;         // 已读节点：由核心从 node_entered 累积
};

// 回溯快照仓库：step_index -> 状态快照
// step_index 的语义是"已消费的边数"，等于快照里 history 的长度
struct RewindStore {
    std::map<size_t, State> snapshots;
};

// 已读节点收集器：订阅 node_entered 事件累积进入过的节点 id
// 核心只认节点 id，不解析 content
class ReadNodeCollector {
  public:
    ReadNodeCollector() : bus_(nullptr) {}

    // 析构时自动退订：避免总线持有已销毁对象的回调
    ~ReadNodeCollector();

    // 订阅诊断总线；返回 Status::InvalidStateRef 表示总线拒绝了订阅
    Status Attach(DiagnosticBus &bus);

    // 主动解除订阅；未绑定时为无操作
    Status Detach();

    // 已读节点集合
    const std::set<std::string> &ReadNodes() const;

  private:
    static void OnDiagnostic(const DiagnosticEvent &event, void *ctx);
    DiagnosticBus *bus_;
    std::set<std::string> read_nodes_;
};

// 回溯检查点记录器：订阅 transition_taken 事件采集状态快照
// 采集时点固定为「边 effects 已应用、current_node_id 已指向目标、目标节点尚未进入」
// 一个记录器只能绑定一个会话与一个仓库；记录器持有会话指针，会话存活期间诊断总线才允许发出事件
class RewindRecorder {
  public:
    RewindRecorder() : bus_(nullptr), session_(nullptr), store_(nullptr) {}

    // 析构时自动退订：避免总线持有已销毁对象的回调
    ~RewindRecorder();

    // 绑定会话与快照仓库并订阅会话的诊断总线
    // 会话未绑定诊断总线时返回 Status::InvalidStateRef
    Status Attach(Session &session, RewindStore &store);

    // 主动解除订阅；未绑定时为无操作
    Status Detach();

  private:
    static void OnDiagnostic(const DiagnosticEvent &event, void *ctx);
    DiagnosticBus *bus_;
    Session *session_;
    RewindStore *store_;
};

// 记录一个回溯快照；step_index 必须是已消费边数（= state.history.size()）
// 步号与状态对不上时返回 Status::InvalidSessionState，且不改动快照仓库
// 记录时会丢弃比 step_index 更晚的快照：回溯后的时间线被重写，旧快照已经失效
Status RecordCheckpoint(RewindStore &store, size_t step_index, const State &state);

// 回溯到指定 step：恢复快照 → 清空挂起态 → 截断历史 → 发出 rewind_applied → 重新推进一次
// 当前有效回溯步号区间为 [0, session.state.history.size()]：被截断掉的旧未来不再可回溯
// 目标不存在，或目标步已被历史截断掉（晚于当前历史长度）时返回 Status::RewindTargetNotFound，
// 此时不修改会话
Status RewindToStep(Session &session, const RewindStore &store, size_t target_step_index);

// 带结果的回溯重载：out_result 返回重新推进后的结果（挂起态或终局）
Status RewindToStep(Session &session, const RewindStore &store, size_t target_step_index,
                    StepResult &out_result);

// 提交槽位存档：把状态与游标序列化后交给后端持久化
// saved_at 是宿主生成的展示用时间串（可为空），只做元数据透传，core 不读取系统时钟。
// 存档不含剧本图：图指针不可持久化，由加载对应剧本重建
Status CommitSlotSave(SaveBackend &backend, int slot, const Session &session,
                      const std::string &saved_at = std::string());

// 读取槽位存档的保存时间串：槽位不存在返回 Status::NodeNotFound，
// 旧存档无该字段时返回 Status::Ok 且 out_stamp 为空；存档损坏返回 Status::InvalidSessionState
Status SlotSaveTimestamp(SaveBackend &backend, int slot, std::string &out_stamp);

// 读取槽位存档：恢复状态与游标；槽位为空时返回 Status::NodeNotFound
// 存档内容损坏时返回 Status::InvalidSessionState（变量只接受 bool/number/string/null 标量）
// 存档游标必须存在于 session.graph 的剧本里，否则返回 Status::NodeNotFound
// 加载失败时 session 保持原样，不会被半途改写
Status LoadSlotSave(SaveBackend &backend, int slot, Session &session);

// 合并全局数据并持久化：结局、表现层上报的 CG、核心累积的已读节点
// 与后端里已持久化的全局数据做并集合并，跨线数据不会丢失
// ending_id 为空串时视为没有新结局可记录
Status CommitEndingToGlobal(SaveBackend &backend, GlobalState &global, const std::string &ending_id,
                            const std::set<std::string> &seen_cgs_from_presentation,
                            const std::set<std::string> &read_nodes_from_core);

// 读取已持久化的全局状态；尚无全局存档时返回 Status::NodeNotFound
Status LoadGlobalState(SaveBackend &backend, GlobalState &out);
