// file_save_backend.h —— 平台层文件存档后端：单 JSON 文件 + 可选键前缀
#pragma once
#include "core/manager.h"

#include <string>

// 把若干键存进 file_path 指向的单个 JSON 文件：{"<key_prefix><key>": "<data>"}
// 文件不存在视为空存储；Load 缺键返回 Status::NodeNotFound，Exists 缺键置 false 返回 Ok
class FileSaveBackend : public SaveBackend {
  public:
    FileSaveBackend(const std::string &file_path, const std::string &key_prefix);

    Status Load(const std::string &key, std::string &out) override;
    Status Save(const std::string &key, const std::string &data) override;
    Status Exists(const std::string &key, bool &out) override;

  private:
    std::string file_path_;
    std::string key_prefix_;
};
