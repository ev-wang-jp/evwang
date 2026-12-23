// wit/src/index.w -- 暂存区
//
// index 是一个二进制文件，记录每个暂存文件的：
//   - 文件路径
//   - 模式 (100644 = 普通文件, 100755 = 可执行)
//   - blob SHA1
//   - 状态 (新增/修改/删除)

import std.io;
import std.os;

// index 条目结构（内存中）
// struct IndexEntry {
//   wstring path;
//   w64 mode;
//   wstring blob_sha;
//   w64 staged;  // 1=已暂存, 0=未暂存
// }

w64 INDEX_MAX = 1024;

w64 entry_count = 0;
wstring entry_paths[INDEX_MAX];
w64 entry_modes[INDEX_MAX];
wstring entry_shas[INDEX_MAX];

// 加载 index 文件到内存
w64 index_load() {
    // TODO: 读取 .wit/index，解析二进制
    entry_count = 0;
    return 0;
}

// 保存内存 index 到文件
w64 index_save() {
    // TODO: 序列化写入 .wit/index
    return 0;
}

// 添加文件到暂存区
w64 cmd_add(wstring filepath) {
    // 1. 读取文件内容
    // TODO: read_file(filepath)

    // 2. 创建 blob 对象
    // TODO: object_write(OBJ_BLOB, content, len)

    // 3. 更新 index 条目
    if (entry_count >= INDEX_MAX) {
        println("wit: index full");
        return 1;
    }
    entry_paths[entry_count] = filepath;
    entry_modes[entry_count] = 0x81A4; // 100644
    // entry_shas[entry_count] = blob_sha;
    entry_count = entry_count + 1;

    // 4. 保存 index
    index_save();

    print("staged: ");
    println(filepath);
    return 0;
}

// 查看工作区状态
w64 cmd_status() {
    index_load();

    println("On branch master");
    println("");

    if (entry_count == 0) {
        println("nothing to commit, working tree clean");
    } else {
        println("Changes to be committed:");
        println("  (use \"wit reset HEAD <file>\" to unstage)");
        println("");
        w64 i = 0;
        while (i < entry_count) {
            print("\tnew file:   ");
            println(entry_paths[i]);
            i = i + 1;
        }
    }
    return 0;
}