// file_save_backend.cpp —— 平台层文件存档后端实现
#include "platform/file_save_backend.h"

#include <json.hpp>

#include <cerrno>
#include <fstream>
#include <iterator>
#include <sys/stat.h>

namespace {

using json = nlohmann::json;

// Status 枚举已冻结，没有独立的 IO 错误码：读取/写入失败统一按“存储不可用”上报
const Status kStorageError = Status::InvalidSessionState;

// 读取整个存储文件并解析为对象；只有路径确实不存在时才视为空存储
Status ReadStore(const std::string &path, json &out) {
    out = json::object();
    // ifstream 打不开时无法区分“不存在”与“存在但不可读”，先用 stat 判定存在性：
    // 目录、权限不足、共享锁等场景必须上报 IO 错误，不能让 Load 误报 NodeNotFound
#if defined(_WIN32)
    struct _stat info;
    const int stat_result = _stat(path.c_str(), &info);
#else
    struct stat info;
    const int stat_result = stat(path.c_str(), &info);
#endif
    if (stat_result != 0) {
        // 仅 ENOENT（路径确不存在）算空存储；其它 stat 失败按 IO 错误上报
        return errno == ENOENT ? Status::Ok : kStorageError;
    }

    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in.is_open()) {
        return kStorageError;
    }
    const std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) {
        return kStorageError;
    }
    const json doc = json::parse(raw, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return kStorageError;
    }
    out = doc;
    return Status::Ok;
}

} // namespace

FileSaveBackend::FileSaveBackend(const std::string &file_path, const std::string &key_prefix)
    : file_path_(file_path), key_prefix_(key_prefix) {
}

Status FileSaveBackend::Load(const std::string &key, std::string &out) {
    json store;
    const Status status = ReadStore(file_path_, store);
    if (status != Status::Ok) {
        return status;
    }
    const json::const_iterator it = store.find(key_prefix_ + key);
    if (it == store.end()) {
        return Status::NodeNotFound;
    }
    if (!it->is_string()) {
        // 非字符串值与解析失败同属内容损坏
        return kStorageError;
    }
    out = it->get<std::string>();
    return Status::Ok;
}

Status FileSaveBackend::Save(const std::string &key, const std::string &data) {
    json store;
    const Status status = ReadStore(file_path_, store);
    if (status != Status::Ok) {
        return status;
    }
    store[key_prefix_ + key] = data;
    // replace 兜底非法 UTF-8：编译期禁用异常，不能让 strict 处理器抛异常
    const std::string raw = store.dump(-1, ' ', false, json::error_handler_t::replace);

    std::ofstream out(file_path_.c_str(), std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return kStorageError;
    }
    out.write(raw.data(), static_cast<std::streamsize>(raw.size()));
    out.close();  // close 内部 flush；析构后再无法从流状态发现写入失败
    if (!out) {
        return kStorageError;
    }
    return Status::Ok;
}

Status FileSaveBackend::Exists(const std::string &key, bool &out) {
    json store;
    const Status status = ReadStore(file_path_, store);
    if (status != Status::Ok) {
        return status;
    }
    out = store.find(key_prefix_ + key) != store.end();
    return Status::Ok;
}
