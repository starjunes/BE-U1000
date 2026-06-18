# -*- coding: utf-8 -*-
"""
gbk2utf8.py - 将工程中所有 GBK/GB2312 编码的源文件批量转换为 UTF-8
             支持扩展名: .c .h .cpp .hpp .s .S .reg .def

用法:
    python gbk2utf8.py           # 转换当前目录及子目录
    python gbk2utf8.py src       # 转换指定目录

转换策略（三档）:
    1. 合法 UTF-8              -> 直接跳过（不动）
    2. 非法 UTF-8，坏字节 < 1% -> 以 UTF-8+replace 修复少量坏字节
    3. 非法 UTF-8，坏字节 >= 1% -> 视为 GBK，整体转换为 UTF-8
"""

import os
import sys

# 需要处理的文件扩展名
TARGET_EXTS = {'.c', '.h', '.cpp', '.hpp', '.s', '.S', '.reg', '.def'}

# 跳过的目录名
SKIP_DIRS = {'__pycache__', '.git', '.svn', '.hg', 'Debug', 'Release', 'debug', 'release'}

# 坏字节比例阈值：超过此比例才当作 GBK 处理，否则以 UTF-8+replace 修复
BAD_BYTE_RATIO_THRESHOLD = 0.01   # 1%


def count_bad_utf8_bytes(raw):
    """统计以 UTF-8 解码时无法处理的字节数量。"""
    decoded = raw.decode('utf-8', errors='replace')
    return decoded.count('\ufffd')


def convert_file(filepath):
    """
    检测并转换单个文件编码。
    返回:
        'skip'         - 已是合法 UTF-8，无需转换
        'fix:N'        - UTF-8 为主但含 N 个坏字节，已以 UTF-8+replace 修复
        'converted:N'  - GBK 整体转换为 UTF-8，含 N 个不可恢复字节
        'error:...'    - 转换失败
    """
    with open(filepath, 'rb') as f:
        raw = f.read()

    # 去掉 UTF-8 BOM（如有）
    if raw.startswith(b'\xef\xbb\xbf'):
        raw = raw[3:]

    # 1. 严格 UTF-8 解码 —— 成功则已是 UTF-8，直接跳过
    try:
        raw.decode('utf-8', errors='strict')
        return 'skip'
    except UnicodeDecodeError:
        pass

    # 2. 统计坏字节比例，决定转换策略
    bad_count = count_bad_utf8_bytes(raw)
    ratio     = bad_count / max(len(raw), 1)

    if ratio < BAD_BYTE_RATIO_THRESHOLD:
        # 坏字节极少（< 1%）：文件主体是 UTF-8，用 replace 修复个别坏字节
        text = raw.decode('utf-8', errors='replace')
        mode = f'fix:{bad_count}'
    else:
        # 坏字节较多：当作 GBK 整体转换
        text = raw.decode('gbk', errors='replace')
        bad_count = text.count('\ufffd')
        mode = f'converted:{bad_count}'

    try:
        with open(filepath, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
        return mode
    except Exception as e:
        return f'error: write failed - {e}'


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else '.'
    root = os.path.abspath(root)

    print(f'扫描目录: {root}')
    print('=' * 60)

    total = converted = fixed = skipped = error_count = 0
    error_files  = []
    fixed_files  = []

    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]

        for filename in filenames:
            ext = os.path.splitext(filename)[1].lower()
            if ext not in TARGET_EXTS:
                continue

            filepath = os.path.join(dirpath, filename)
            relpath  = os.path.relpath(filepath, root)
            total   += 1

            result = convert_file(filepath)

            if result == 'skip':
                skipped += 1
            elif result.startswith('fix:'):
                n = result.split(':')[1]
                fixed += 1
                fixed_files.append((relpath, int(n)))
                print(f'[修复] {relpath}  (UTF-8修复 {n} 个坏字节)')
            elif result.startswith('converted:'):
                n = int(result.split(':')[1])
                converted += 1
                if n > 0:
                    print(f'[转换] {relpath}  ⚠ {n} 个字节不可恢复')
                else:
                    print(f'[转换] {relpath}')
            else:
                error_count += 1
                error_files.append((relpath, result))
                print(f'[错误] {relpath}: {result}')

    print('=' * 60)
    print(f'扫描完成！共处理 {total} 个文件')
    print(f'  GBK→UTF-8 转换  : {converted}')
    print(f'  UTF-8 坏字节修复 : {fixed}')
    print(f'  已是UTF-8(跳过)  : {skipped}')
    print(f'  失败             : {error_count}')

    if error_files:
        print('\n失败文件:')
        for f, reason in error_files:
            print(f'  {f}  ({reason})')

    if fixed_files:
        print('\nUTF-8 修复文件（含不可恢复坏字节，建议人工核查注释）:')
        for f, n in fixed_files:
            print(f'  {f}  ({n} 处)')


if __name__ == '__main__':
    main()
