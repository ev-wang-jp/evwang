import std.json;
import std.str;

// M2 json.w end-to-end verification: parse / path lookup / arr / serialize
w32 main() {
    wstring o = "                                      ";
    wstring ser = "                                      ";

    // ---- parse object + path lookup ----
    if (json_parse("{\"name\":\"alice\",\"age\":30,\"ok\":true,\"nil\":null}") != 1) {
        puts("FAIL parse obj"); return 0;
    }
    if (json_type() != 0) { puts("FAIL type root"); return 0; }
    if (json_get("name", o, 40) == 0 || strcmp(o, "alice") != 0) { puts("FAIL name"); puts(o); return 0; }
    if (json_get("age", o, 40) == 0 || strcmp(o, "30") != 0) { puts("FAIL age"); return 0; }
    if (json_get("ok", o, 40) == 0 || strcmp(o, "true") != 0) { puts("FAIL ok"); return 0; }
    if (json_get("nil", o, 40) == 0 || strcmp(o, "null") != 0) { puts("FAIL nil"); return 0; }
    if (json_get("missing", o, 40) != 0) { puts("FAIL missing"); return 0; }
    puts("json obj OK");

    // ---- nested object ----
    if (json_parse("{\"user\":{\"profile\":{\"name\":\"bob\",\"tags\":[1,2,3]}}}") != 1) {
        puts("FAIL parse nested"); return 0;
    }
    if (json_get("user.profile.name", o, 40) == 0 || strcmp(o, "bob") != 0) { puts("FAIL nested"); puts(o); return 0; }
    if (json_get("user.profile.tags.1", o, 40) == 0 || strcmp(o, "2") != 0) { puts("FAIL arr idx"); puts(o); return 0; }
    if (json_type() != 0) { puts("FAIL type nested"); return 0; }
    puts("json nested OK");

    // ---- array APIs ----
    if (json_arr_len("user.profile.tags") != 3) { puts("FAIL arr_len"); return 0; }
    if (json_arr_get("user.profile.tags", 0, o, 40) == 0 || strcmp(o, "1") != 0) { puts("FAIL arr_get0"); return 0; }
    if (json_arr_get("user.profile.tags", 5, o, 40) != 0) { puts("FAIL arr oob"); return 0; }
    if (json_arr_get("user.profile", 0, o, 40) != 0) { puts("FAIL arr on obj"); return 0; }
    if (json_arr_len("user.profile") != -1) { puts("FAIL arr_len obj"); return 0; }
    puts("json arr OK");

    // ---- string escapes ----
    // source (W): "{\"s\":\"a\\nb\\\"c\"}"  ->  JSON text: {"s":"a\nb\"c"}
    if (json_parse("{\"s\":\"a\\nb\\\"c\"}") != 1) { puts("FAIL parse esc"); return 0; }
    if (json_get("s", o, 40) == 0) { puts("FAIL get esc"); return 0; }
    if (o[0] != 97 || o[1] != 10 || o[2] != 98 || o[3] != 34 || o[4] != 99) {
        puts("FAIL esc bytes"); return 0;
    }
    puts("json esc OK");

    // ---- serialize roundtrip ----
    if (json_parse("{\"a\":1,\"b\":[true,\"x\"],\"n\":11}") != 1) { puts("FAIL parse ser"); return 0; }
    w32 nlen = json_stringify(ser, 40);
    if (nlen < 0) { puts("FAIL stringify err"); return 0; }
    if (strcmp(ser, "{\"a\":1,\"b\":[true,\"x\"],\"n\":11}") != 0) {
        puts("FAIL stringify text"); puts(ser); return 0;
    }
    puts("json stringify OK");

    // ---- invalid inputs rejected ----
    if (json_parse("{\"a\":}") != 0) { puts("FAIL bad1"); return 0; }
    if (json_parse("{\"a\":1,}") != 0) { puts("FAIL bad2"); return 0; }
    if (json_parse("[1,]") != 0) { puts("FAIL bad3"); return 0; }
    if (json_parse("[1]x") != 0) { puts("FAIL bad4"); return 0; }
    if (json_parse("{\"a\" 1}") != 0) { puts("FAIL bad5"); return 0; }
    puts("json bad OK");

    puts("json OK");
    return 0;
}