// wit/src/object.w -- 对象模型
//
// wit 使用内容寻址存储（content-addressed storage），与 git 相同：
//   - 每个对象由其内容的 SHA1 哈希唯一标识
//   - 对象类型：blob / tree / commit / tag
//
// 对象存储格式：
//   "<type> <size>\0<content>"
//   然后 zlib 压缩，存入 .wit/objects/<sha1[0:2]>/<sha1[2:40]>

import std.io;

// 对象类型
w64 OBJ_BLOB = 0;
w64 OBJ_TREE = 1;
w64 OBJ_COMMIT = 2;
w64 OBJ_TAG = 3;

wstring obj_type_name(w64 type) {
    if (type == OBJ_BLOB) { return "blob"; }
    if (type == OBJ_TREE) { return "tree"; }
    if (type == OBJ_COMMIT) { return "commit"; }
    if (type == OBJ_TAG) { return "tag"; }
    return "unknown";
}

// 计算对象的 SHA1
w64 object_hash(w64 type, wstring content, w64 len, wstring sha_out) {
    // TODO: 拼接 "type len\0content"，计算 SHA1
    // 临时：生成伪 SHA1（40 字符 hex）
    w64 i = 0;
    while (i < 40) {
        sha_out[i] = '0' + (i % 10);
        i = i + 1;
    }
    sha_out[40] = 0;
    return 0;
}

// 写入对象到对象库
w64 object_write(w64 type, wstring content, w64 len) {
    wstring sha = "";
    object_hash(type, content, len, sha);

    // TODO: zlib 压缩
    // TODO: 写入 .wit/objects/<sha[0:2]>/<sha[2:40]>

    print("wrote ");
    print(obj_type_name(type));
    print(" ");
    println(sha);
    return 0;
}

// 从对象库读取
w64 object_read(wstring sha, w64* type_out, wstring content_out, w64* len_out) {
    // TODO: 读取 .wit/objects/<sha[0:2]>/<sha[2:40]>
    // TODO: zlib 解压
    // TODO: 解析 header "type size\0"
    return 0;
}