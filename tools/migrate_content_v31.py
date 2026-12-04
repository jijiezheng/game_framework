#!/usr/bin/env python3
# migrate_content_v31.py —— 把旧式 content.lines 提升为 v3.1 契约剧本
#
# 这是迁移器，不属于框架代码：框架本身不认识旧结构，也不会做字段回退。
# 输入/输出分离，原产物不被修改。
import argparse
import json
import os
import sys


def normalize_breaks(text):
    """把旧脚本里的字面量 \\N / \\n 转成真实换行。"""
    return text.replace("\\N", "\n").replace("\\n", "\n")


def join_lines(lines):
    """把 lines[] 合成单段台词；优先 zh，缺省回退 jp。"""
    parts = []
    for item in lines:
        if not isinstance(item, dict):
            continue
        text = item.get("zh") or item.get("jp") or ""
        text = normalize_breaks(text)
        if text:
            parts.append(text)
    return "\n".join(parts)


def convert_node(node):
    """只保留 v3.1 content 字段；非 presentation 节点置空载荷。"""
    content = node.get("content")
    if node.get("kind") != "presentation" or not isinstance(content, dict):
        node["content"] = {}
        return 0
    lines = content.get("lines")
    text = join_lines(lines) if isinstance(lines, list) else ""
    node["content"] = {
        "dialogue": {
            "speaker": "",
            "speakerId": "",
            "text": text,
            "pacing": {"type": "wait_input"},
        }
    }
    return 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", default="romfs/script/story.graph.json")
    parser.add_argument("--output", default="romfs/script/story.v31.graph.json")
    args = parser.parse_args()

    root = os.getcwd()
    src = args.input if os.path.isabs(args.input) else os.path.join(root, args.input)
    dst = args.output if os.path.isabs(args.output) else os.path.join(root, args.output)

    with open(src, "r", encoding="utf-8") as fp:
        graph = json.load(fp)

    migrated = 0
    for node in graph.get("nodes", []):
        migrated += convert_node(node)

    with open(dst, "w", encoding="utf-8") as fp:
        json.dump(graph, fp, ensure_ascii=False, separators=(",", ":"))

    size = os.path.getsize(dst)
    print("nodes=%d presentation=%d output=%s bytes=%d" %
          (len(graph.get("nodes", [])), migrated, dst, size))
    return 0


if __name__ == "__main__":
    sys.exit(main())
