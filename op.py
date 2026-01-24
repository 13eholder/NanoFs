import os
import stat
import time


def demonstrate_fs_operations():
    """
    演示使用 os 库进行 Linux 文件系统操作
    根路径设置为 ~/fuse-test/mp
    """
    # 1. 设置根路径 (使用 os.path.expanduser 处理 ~)
    root_path = os.path.expanduser("~/fuse-test/mp")
    print(f"=== Linux 文件系统操作演示 ===")
    print(f"根路径: {root_path}\n")

    # 2. 确保根目录存在 (如果不存在则创建)
    try:
        os.makedirs(root_path, exist_ok=True)  # makedirs 可以创建多级目录
        print(f"2. 确保根目录存在: {root_path}")
    except PermissionError as e:
        print(f"错误: 无法创建目录 {root_path}: {e}")
        return
    except Exception as e:
        print(f"错误: {e}")
        return

    # 3. 切换到根目录
    try:
        os.chdir(root_path)
        print(f"3. 切换到根目录: {os.getcwd()}")
    except PermissionError as e:
        print(f"错误: 无法切换到目录 {root_path}: {e}")
        return

    # 4. 创建测试子目录
    test_dir = "demo_directory"
    test_dir_path = os.path.join(root_path, test_dir)  # 使用 os.path.join 构建完整路径
    try:
        os.mkdir(test_dir_path)
        print(f"4. 已创建子目录: {test_dir_path}")
    except FileExistsError:
        print(f"4. 子目录 {test_dir_path} 已存在，跳过创建。")
    except Exception as e:
        print(f"错误: 创建目录失败 {test_dir_path}: {e}")
        return

    # 5. 切换到测试子目录
    try:
        os.chdir(test_dir_path)
        print(f"5. 切换到子目录: {os.getcwd()}")
    except Exception as e:
        print(f"错误: 无法切换到子目录 {test_dir_path}: {e}")
        return

    # 6. 创建测试文件
    filename = "test_file.txt"
    file_path = os.path.join(test_dir_path, filename)
    try:
        with open(file_path, 'w') as f:
            f.write("Hello, Linux File System!\nThis is a test file.\n")
        print(f"6. 已创建文件: {file_path}")
    except Exception as e:
        print(f"错误: 创建文件失败 {file_path}: {e}")
        return

    # 7. 列出当前目录内容
    try:
        contents = os.listdir('.')
        print(f"7. 当前目录 ({os.getcwd()}) 内容: {contents}")
    except Exception as e:
        print(f"错误: 无法列出目录内容: {e}")

    # 8. 获取文件状态 (stat)
    try:
        file_stat = os.stat(filename)
        print(f"8. 文件 {filename} 状态信息:")
        print(f"   - 大小: {file_stat.st_size} 字节")
        print(f"   - 创建时间: {time.ctime(file_stat.st_ctime)}")
        print(f"   - 修改时间: {time.ctime(file_stat.st_mtime)}")
        print(f"   - 权限模式: {oct(file_stat.st_mode)}")
    except Exception as e:
        print(f"错误: 获取文件状态失败 {filename}: {e}")

    # 9. 修改文件权限 (chmod)
    try:
        # 设置为 rw-r--r-- (644)
        os.chmod(filename, stat.S_IRUSR | stat.S_IWUSR |
                 stat.S_IRGRP | stat.S_IROTH)
        updated_stat = os.stat(filename)
        print(f"9. 修改权限后，{filename} 的权限模式: {oct(updated_stat.st_mode)}")
    except Exception as e:
        print(f"错误: 修改文件权限失败 {filename}: {e}")

    # 10. 重命名文件
    new_filename = "renamed_file.txt"
    new_file_path = os.path.join(test_dir_path, new_filename)
    try:
        os.rename(filename, new_filename)
        print(f"10. 文件已重命名为: {new_file_path}")
    except Exception as e:
        print(f"错误: 重命名文件失败 {filename} -> {new_filename}: {e}")

    # 11. 检查文件/目录是否存在
    try:
        if os.path.exists(new_filename):
            print(f"11. 文件 {new_filename} 存在。")
        else:
            print(f"11. 文件 {new_filename} 不存在。")
    except Exception as e:
        print(f"错误: 检查文件存在性失败 {new_filename}: {e}")

    # 12. 检查是否为文件或目录
    try:
        if os.path.isfile(new_filename):
            print(f"12. {new_filename} 是一个文件。")
        if os.path.isdir(test_dir):
            print(f"12. {test_dir} 是一个目录。")
    except Exception as e:
        print(f"错误: 检查文件/目录类型失败: {e}")

    # 13. 获取绝对路径
    try:
        abs_path = os.path.abspath(new_filename)
        print(f"13. {new_filename} 的绝对路径: {abs_path}")
    except Exception as e:
        print(f"错误: 获取绝对路径失败 {new_filename}: {e}")

    # 14. 路径分割与合并
    try:
        dirname, basename = os.path.split(abs_path)
        print(f"14. 路径分割 - 目录: {dirname}, 文件名: {basename}")
        joined_path = os.path.join(dirname, "another_file.txt")
        print(f"14. 路径合并: {joined_path}")
    except Exception as e:
        print(f"错误: 路径操作失败: {e}")

    # 15. 创建符号链接 (symlink)
    symlink_name = "symlink_to_file"
    try:
        os.symlink(new_filename, symlink_name)
        print(f"15. 已创建符号链接: {symlink_name} -> {new_filename}")
    except FileExistsError:
        print(f"15. 符号链接 {symlink_name} 已存在，跳过创建。")
    except Exception as e:
        print(f"错误: 创建符号链接失败 {symlink_name} -> {new_filename}: {e}")

    # 16. 删除文件
    try:
        os.remove(new_filename)
        print(f"16. 已删除文件: {new_filename}")
    except Exception as e:
        print(f"错误: 删除文件失败 {new_filename}: {e}")

    # 17. 删除符号链接
    try:
        os.remove(symlink_name)
        print(f"17. 已删除符号链接: {symlink_name}")
    except Exception as e:
        print(f"错误: 删除符号链接失败 {symlink_name}: {e}")

    # 18. 切换回根目录
    try:
        os.chdir(root_path)
        print(f"18. 切换回根目录: {os.getcwd()}")
    except Exception as e:
        print(f"错误: 无法切换回根目录 {root_path}: {e}")

    # 19. 删除测试子目录
    try:
        os.rmdir(test_dir_path)  # rmdir 只能删除空目录
        print(f"19. 已删除子目录: {test_dir_path}")
    except OSError as e:  # 如果目录非空，rmdir 会抛出 OSError
        print(f"警告: 无法删除子目录 {test_dir_path} (可能非空或有其他错误): {e}")
    except Exception as e:
        print(f"错误: 删除子目录失败 {test_dir_path}: {e}")

    print("\n=== 演示结束 ===")


def test_basic_file():
    mp: str = "/home/zmy/fuse-test/mp"
    hello: str = f"{mp}/hello.txt"

    fd: int = os.open(hello, os.O_CREAT | os.O_RDWR)
    sz: int = os.write(fd, b"hello world")
    os.lseek(fd, 0, os.SEEK_SET)
    buf: bytes = os.read(fd, sz)
    print(buf)
    os.close(fd)
    os.unlink(hello)
    print("=== 演示结束 ===")


def test_basic_dir():
    pass
    mp: str = "/home/zmy/fuse-test/mp"
    print(os.listdir(mp))
    # basic: str = f"{mp}/basic"
    # filenames: list[str] = [f"{basic}/{i}" for i in range(10)]
    # os.makedirs(basic)
    # for filename in filenames:
    #     print(filename)
    #     fd: int = os.open(filename, os.O_CREAT | os.O_RDWR)
    #     os.close(fd)
    # os.listdir(basic)
    # os.rmdir(basic)
    # print("=== 演示结束 ===")


if __name__ == "__main__":
    # demonstrate_fs_operations()
    test_basic_file()
    test_basic_dir()
