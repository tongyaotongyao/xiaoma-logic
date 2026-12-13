# -*- coding: utf-8 -*-
"""
小马逻辑 (XiaomaLogic) Gemini 网页端自动进度与代码同步工具。

功能：
1. 生成 PROJECT_STATUS.txt（同步时间、Git 分支与最近 10 条提交、精简目录树、阶段计划与备注）。
2. 生成 CODE_SNAPSHOT.txt（汇总 Source/ 与 Tests/ 下的核心源码，严格限制 <= 1.5MB）。
3. 同步 Previews/ 下由 capture_showcase.bat 生成的最新实机截图到 screenshots/（固定文件名覆盖）。
4. 校验并控制整个同步目录总体积 <= 20MB。
5. 若目标云盘目录暂不可访问，输出清晰提示并优雅退出（不阻塞主流程）。
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from datetime import datetime
from pathlib import Path

# 默认同步目标目录（可通过 --target 或环境变量 XIAOMA_GEMINI_SYNC_DIR 覆盖）
DEFAULT_TARGET_DIR = r"G:\我的云端硬盘\XiaomaSync"

# 体积限制常量（字节）
MAX_SNAPSHOT_BYTES = int(1.5 * 1024 * 1024)  # 1.5 MB
MAX_TOTAL_SYNC_BYTES = 20 * 1024 * 1024      # 20 MB

# 遍历目录树时严格忽略的重型/无关目录
IGNORED_TREE_DIRS = {
    "Content",
    "Binaries",
    "Intermediate",
    "Saved",
    ".git",
    "DerivedDataCache",
    "__pycache__",
    ".vs",
    "AssetStaging",
    "mcp-runtime",
    "uemcp-runtime",
    "node_modules",
}

# 代码快照收集的扩展名与目录
CODE_EXTENSIONS = {".h", ".cpp", ".py", ".cs"}
CODE_ROOTS = ("Source", "Tests")

# capture_showcase.bat 最新截图到固定目标文件名的映射
SCREENSHOT_MAPPING = [
    ("Previews/lvl13_board.png", "latest_board.png", "默认棋盘视角"),
    ("Previews/lvl13_overview.png", "latest_overview.png", "Tab 全局视角"),
    ("Previews/p6_menu.png", "latest_menu.png", "主菜单悬绳木板 UI"),
    ("Previews/latest_levels.png", "latest_levels.png", "选关悬绳木板 UI"),
    ("Previews/lvl18_bridge.png", "latest_bridge.png", "第 18 关木桥与冰面"),
    ("Previews/lvl21_gate.png", "latest_gate.png", "第 21 关围栏与开关"),
    ("Previews/p6_settings.png", "latest_settings.png", "设置弹窗 UI"),
    ("Previews/p6_won.png", "latest_won.png", "过关庆祝与彩纸动效"),
]


def format_size(num_bytes: int) -> str:
    """将字节数格式化为易读字符串。"""
    if num_bytes < 1024:
        return f"{num_bytes} B"
    if num_bytes < 1024 * 1024:
        return f"{num_bytes / 1024:.2f} KB"
    return f"{num_bytes / (1024 * 1024):.2f} MB"


def run_git(project_root: Path, args: list[str]) -> str:
    """安全执行 git 命令并返回 UTF-8 文本。"""
    try:
        proc = subprocess.run(
            ["git", "-c", "core.quotepath=false", *args],
            cwd=str(project_root),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=10,
        )
        if proc.returncode == 0:
            return proc.stdout.strip()
        return f"(git 命令执行失败: {proc.stderr.strip() or proc.returncode})"
    except Exception as exc:
        return f"(无法执行 git: {exc})"


def build_compact_tree(project_root: Path, dir_names: tuple[str, ...]) -> str:
    """生成指定子目录的精简目录树，严格忽略重型目录。"""
    lines: list[str] = []
    for name in dir_names:
        base = project_root / name
        if not base.exists():
            lines.append(f"{name}/ (不存在)")
            continue
        lines.append(f"{name}/")
        _walk_tree(base, prefix="  ", lines=lines, depth=0, max_depth=4)
    return "\n".join(lines)


def _walk_tree(
    current: Path,
    prefix: str,
    lines: list[str],
    depth: int,
    max_depth: int,
) -> None:
    """递归构建精简目录树，跳过重型目录。"""
    if depth >= max_depth:
        lines.append(f"{prefix}... (已达到最大深度 {max_depth})")
        return

    try:
        entries = sorted(
            current.iterdir(),
            key=lambda p: (not p.is_dir(), p.name.lower()),
        )
    except OSError as exc:
        lines.append(f"{prefix}(无法读取: {exc})")
        return

    for entry in entries:
        if entry.is_dir():
            if entry.name in IGNORED_TREE_DIRS or entry.name.startswith("."):
                continue
            lines.append(f"{prefix}{entry.name}/")
            _walk_tree(entry, prefix + "  ", lines, depth + 1, max_depth)
        else:
            lines.append(f"{prefix}{entry.name}")


def summarize_visual_overhaul_plan(project_root: Path) -> str:
    """读取并摘要 visual_overhaul_plan.md（若存在）。"""
    candidates = [
        project_root / "visual_overhaul_plan.md",
        project_root / "Docs" / "Team" / "visual_overhaul_plan.md",
    ]
    plan_path = next((p for p in candidates if p.is_file()), None)
    if plan_path is None:
        return "（当前工程根目录及 Docs/Team/ 下未发现 visual_overhaul_plan.md，跳过计划摘要。）"

    try:
        text = plan_path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        return f"（读取 {plan_path.name} 失败: {exc}）"

    total_done = len(re.findall(r"^\s*[-*]\s*\[[xX]\]", text, re.MULTILINE))
    total_todo = len(re.findall(r"^\s*[-*]\s*\[\s\]", text, re.MULTILINE))
    headings = [
        line.strip()
        for line in text.splitlines()
        if line.lstrip().startswith("#")
    ][:15]

    summary_lines = [
        f"来源文件: {plan_path.relative_to(project_root).as_posix()}",
        f"任务进度统计: 已完成 {total_done} 项 / 待完成 {total_todo} 项",
    ]
    if headings:
        summary_lines.append("核心章节:")
        summary_lines.extend(f"  {h}" for h in headings)
    return "\n".join(summary_lines)


def read_sync_note(project_root: Path) -> str:
    """读取 Tools/gemini_sync_note.txt 内容。"""
    note_path = project_root / "Tools" / "gemini_sync_note.txt"
    if not note_path.is_file():
        return "（未找到 Tools/gemini_sync_note.txt）"
    try:
        return note_path.read_text(encoding="utf-8", errors="replace").strip()
    except OSError as exc:
        return f"（读取 Tools/gemini_sync_note.txt 失败: {exc}）"


def generate_project_status(project_root: Path) -> str:
    """构建 PROJECT_STATUS.txt 全文。"""
    now_str = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    branch = run_git(project_root, ["branch", "--show-current"])
    git_log = run_git(project_root, ["log", "-n", "10", "--oneline"])
    tree_text = build_compact_tree(project_root, ("Source", "Tests", "Tools"))
    plan_summary = summarize_visual_overhaul_plan(project_root)
    sync_note = read_sync_note(project_root)

    sections = [
        "================================================================",
        "XiaomaLogic (小马逻辑) - Gemini 同步状态报告",
        "================================================================",
        f"最后同步时间: {now_str}",
        f"当前 Git 分支: {branch}",
        "",
        "--- 最新 10 条 Git 提交 (git log --oneline) ---",
        git_log,
        "",
        "--- 本轮阶段总结、测试结果与遗留问题 (Tools/gemini_sync_note.txt) ---",
        sync_note,
        "",
        "--- visual_overhaul_plan.md 进度摘要 ---",
        plan_summary,
        "",
        "--- 精简工程目录树 (Source / Tests / Tools) ---",
        tree_text,
        "",
    ]
    return "\n".join(sections)


def collect_code_files(project_root: Path) -> list[tuple[int, str, Path]]:
    """
    收集 Source/ 和 Tests/ 下的核心代码文件，并按关键优先级排序：
    0: Source/ 下的 .h / .cpp（核心 C++ 逻辑优先）
    1: Source/ 下的其他支持文件 (.cs / .py)
    2: Tests/ 下的测试文件
    """
    collected: list[tuple[int, str, Path]] = []
    for root_name in CODE_ROOTS:
        root_dir = project_root / root_name
        if not root_dir.exists():
            continue
        for path in root_dir.rglob("*"):
            if not path.is_file():
                continue
            if any(part in IGNORED_TREE_DIRS for part in path.parts):
                continue
            ext = path.suffix.lower()
            if ext not in CODE_EXTENSIONS:
                continue
            rel = path.relative_to(project_root).as_posix()
            if root_name == "Source" and ext in {".h", ".cpp"}:
                priority = 0
            elif root_name == "Source":
                priority = 1
            else:
                priority = 2
            collected.append((priority, rel, path))

    collected.sort(key=lambda item: (item[0], item[1].lower()))
    return collected


def generate_code_snapshot(project_root: Path) -> tuple[str, int, int, bool]:
    """
    拼接 CODE_SNAPSHOT.txt 内容并严格限制在 1.5MB 以内。
    返回: (文本内容, 已收录文件数, 总候选文件数, 是否发生截断)
    """
    files = collect_code_files(project_root)
    now_str = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    header = (
        f"# XiaomaLogic 核心代码快照\n"
        f"# 生成时间: {now_str}\n"
        f"# 体积上限: {format_size(MAX_SNAPSHOT_BYTES)}\n\n"
    )
    footer_reserve = 512  # 预留截断提示信息字节
    chunks: list[bytes] = [header.encode("utf-8")]
    current_bytes = len(chunks[0])

    included_count = 0
    skipped_files: list[str] = []

    for _, rel_path, file_path in files:
        try:
            content = file_path.read_text(encoding="utf-8", errors="replace")
        except OSError as exc:
            content = f"// (读取失败: {exc})\n"

        block = f"===== FILE: {rel_path} =====\n{content.rstrip()}\n\n"
        block_bytes = block.encode("utf-8")

        if current_bytes + len(block_bytes) + footer_reserve > MAX_SNAPSHOT_BYTES:
            skipped_files.append(rel_path)
            continue

        chunks.append(block_bytes)
        current_bytes += len(block_bytes)
        included_count += 1

    truncated = len(skipped_files) > 0
    if truncated:
        notice = (
            f"===== TRUNCATED NOTICE =====\n"
            f"已达到 {format_size(MAX_SNAPSHOT_BYTES)} 体积上限，另有 {len(skipped_files)} 个非优先文件被跳过：\n"
            + "\n".join(f"- {p}" for p in skipped_files[:20])
            + ("\n..." if len(skipped_files) > 20 else "")
            + "\n"
        )
        chunks.append(notice.encode("utf-8"))

    final_text = b"".join(chunks).decode("utf-8", errors="replace")
    return final_text, included_count, len(files), truncated


def sync_screenshots(project_root: Path, screenshots_dir: Path) -> list[tuple[str, int]]:
    """
    将 capture_showcase.bat 最新输出的截图以固定文件名覆盖同步到 screenshots/。
    同时清理不在同步清单中的旧截图，避免堆积。
    """
    screenshots_dir.mkdir(parents=True, exist_ok=True)
    expected_names = {dst_name for _, dst_name, _ in SCREENSHOT_MAPPING}

    # 清理旧的无关文件
    for existing in screenshots_dir.iterdir():
        if existing.is_file() and existing.name not in expected_names:
            try:
                existing.unlink()
            except OSError:
                pass

    synced: list[tuple[str, int]] = []
    for src_rel, dst_name, _ in SCREENSHOT_MAPPING:
        src_path = project_root / src_rel
        if not src_path.is_file():
            continue
        dst_path = screenshots_dir / dst_name
        shutil.copy2(src_path, dst_path)
        synced.append((f"screenshots/{dst_name}", dst_path.stat().st_size))
    return synced


def enforce_total_size_limit(target_dir: Path, max_bytes: int) -> tuple[int, list[str]]:
    """
    检查同步目录总体积，若超过 20MB 则按策略清理多余文件或最旧的非核心文件。
    """
    removed: list[str] = []
    protected = {"PROJECT_STATUS.txt", "CODE_SNAPSHOT.txt"}

    def list_all_files() -> list[Path]:
        return [p for p in target_dir.rglob("*") if p.is_file()]

    all_files = list_all_files()
    total = sum(p.stat().st_size for p in all_files)

    if total <= max_bytes:
        return total, removed

    # 优先删除非受保护文件（从大到小或从旧到新）
    candidates = sorted(
        [p for p in all_files if p.name not in protected],
        key=lambda p: p.stat().st_mtime,
    )
    for victim in candidates:
        if total <= max_bytes:
            break
        size = victim.stat().st_size
        try:
            victim.unlink()
            total -= size
            removed.append(victim.relative_to(target_dir).as_posix())
        except OSError:
            pass

    return total, removed


def check_target_accessible(target_dir: Path) -> tuple[bool, str]:
    """检查同步目标目录或其云盘父目录是否可访问且可写。"""
    parent_dir = target_dir.parent
    if not parent_dir.exists():
        return False, f"云盘父目录不可访问（可能未挂载或路径不存在）: {parent_dir}"
    try:
        target_dir.mkdir(parents=True, exist_ok=True)
        probe = target_dir / ".sync_write_probe"
        probe.write_text("ok", encoding="utf-8")
        probe.unlink()
        return True, ""
    except OSError as exc:
        return False, f"同步目标目录不可写 ({target_dir}): {exc}"


def main() -> int:
    parser = argparse.ArgumentParser(description="同步 XiaomaLogic 状态与源码到 Gemini 云盘目录")
    parser.add_argument(
        "--target",
        default=os.environ.get("XIAOMA_GEMINI_SYNC_DIR", DEFAULT_TARGET_DIR),
        help=f"同步目标目录（默认: {DEFAULT_TARGET_DIR}）",
    )
    parser.add_argument(
        "--quiet",
        action="store_true",
        help="静默模式，仅输出简短结果",
    )
    args = parser.parse_args()

    # 工具位于 <ProjectRoot>/Tools/sync_to_gemini.py
    project_root = Path(__file__).resolve().parent.parent
    target_dir = Path(args.target)

    accessible, reason = check_target_accessible(target_dir)
    if not accessible:
        print(f"[WARN] Gemini 同步已跳过：{reason}")
        print("[WARN] 主流程不受影响，待云盘就绪后可重新运行 sync_to_gemini.bat。")
        return 0

    # 1. 生成 PROJECT_STATUS.txt
    status_text = generate_project_status(project_root)
    status_path = target_dir / "PROJECT_STATUS.txt"
    status_path.write_text(status_text, encoding="utf-8", newline="\n")

    # 2. 生成 CODE_SNAPSHOT.txt
    snapshot_text, inc_cnt, total_cnt, truncated = generate_code_snapshot(project_root)
    snapshot_path = target_dir / "CODE_SNAPSHOT.txt"
    snapshot_path.write_text(snapshot_text, encoding="utf-8", newline="\n")

    # 3. 同步最新实机截图
    synced_shots = sync_screenshots(project_root, target_dir / "screenshots")

    # 4. 控制总体积 <= 20MB
    total_size, removed = enforce_total_size_limit(target_dir, MAX_TOTAL_SYNC_BYTES)

    if args.quiet:
        print(
            f"[GeminiSync] 完成 -> {target_dir} "
            f"(源码 {inc_cnt}/{total_cnt}, 截图 {len(synced_shots)} 张, 总体积 {format_size(total_size)})"
        )
        return 0

    print("============================================================")
    print(f"[GeminiSync] 同步成功 -> {target_dir}")
    print("============================================================")
    print(f"  - PROJECT_STATUS.txt : {format_size(status_path.stat().st_size)}")
    trunc_tag = " (已按优先策略截断)" if truncated else ""
    print(
        f"  - CODE_SNAPSHOT.txt  : {format_size(snapshot_path.stat().st_size)} "
        f"[{inc_cnt}/{total_cnt} 个文件{trunc_tag}]"
    )
    if synced_shots:
        for rel_shot, shot_size in synced_shots:
            print(f"  - {rel_shot:<20}: {format_size(shot_size)}")
    else:
        print("  - screenshots/       : (Previews/ 下暂无可同步的 showcase 截图)")
    if removed:
        print(f"  - 已清理超限旧文件   : {', '.join(removed)}")
    print(f"  - 同步目录总体积     : {format_size(total_size)} / {format_size(MAX_TOTAL_SYNC_BYTES)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
