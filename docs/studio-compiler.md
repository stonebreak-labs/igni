# Ignite UI Studio — In-Browser C11 Compiler (`cc.wasm`)

Ignite Studio compiles arbitrary ISO C11 directly in the browser with **zero server**, using a minimal ~50-line patch on top of MIT-licensed [`tyfkda/xcc`](https://github.com/tyfkda/xcc) (`wcc-gen2`).

- **Lazy-loaded only on `#/studio`:** `0 KB` added to initial site load.
- **Off-main-thread Web Worker:** `site/studio/studio_worker.js` runs `cc.wasm` inside an in-memory WASI `snapshot_preview1` VFS so 144 Hz UI rendering never drops a frame.
- **Shared linear memory & indirect function table:** Guest snippets share the host's `memory` (confined to a dedicated `128 KB` aligned `g_studio_sandbox_mem[]` buffer with `32 KB` downward stack + `96 KB` upward static data) and `__indirect_function_table` (offset at `--table-base=<N>` so guest callbacks never collide with host function pointers).

## Reproducing `site/studio/cc.wasm`

```bash
git clone --depth 1 https://github.com/tyfkda/xcc /tmp/xcc_build_studio
cd /tmp/xcc_build_studio
# Apply the patch below to src/wcc/{wasm_linker.h,wasm_linker.c,wcc.c}
make -j OPTIMIZE="-O2 -DNDEBUG" wcc-gen2
cp cc.wasm /path/to/ignite-ui/site/studio/cc.wasm
cp LICENSE /path/to/ignite-ui/site/studio/LICENSE-xcc.txt
```

Regenerate the bundled SDK header archive (pure ISO C11, zero Python):

```bash
make studio-sdk
```

## Exact `tyfkda/xcc` Linker Patch (`-Wl,--import-memory`, `-Wl,--import-table`, `-Wl,--table-base=<N>`)

```diff
diff --git a/src/wcc/wasm_linker.h b/src/wcc/wasm_linker.h
--- a/src/wcc/wasm_linker.h
+++ b/src/wcc/wasm_linker.h
@@ -16,6 +16,9 @@ typedef struct {
   bool allow_undefined;
   bool export_all;
   bool export_table;
+  bool import_memory;
+  bool import_table;
+  uint32_t table_base;
 } WasmLinkerOptions;

diff --git a/src/wcc/wcc.c b/src/wcc/wcc.c
--- a/src/wcc/wcc.c
+++ b/src/wcc/wcc.c
@@ -253,15 +253,24 @@ static void parse_linker_options(const char *arg, WasmLinkerOptions *lopts) {
     OPT_ALLOW_UNDEFINED,
     OPT_EXPORT_ALL,
     OPT_EXPORT_TABLE,
+    OPT_IMPORT_MEMORY,
+    OPT_IMPORT_TABLE,
   };
   static const struct option kOptions[] = {
     {"-allow-undefined", no_argument, OPT_ALLOW_UNDEFINED},
     {"-export-all", no_argument, OPT_EXPORT_ALL},
     {"-export-table", no_argument, OPT_EXPORT_TABLE},
+    {"-import-memory", no_argument, OPT_IMPORT_MEMORY},
+    {"-import-table", no_argument, OPT_IMPORT_TABLE},

     {NULL},
   };

+  if (strncmp(arg, "-table-base=", 12) == 0) {
+    lopts->table_base = (uint32_t)strtoul(arg + 12, NULL, 10);
+    return;
+  }
+
   for (int i = 0; ; ++i) {
     if (kOptions[i].name == NULL)
       break;
@@ -277,6 +286,12 @@ static void parse_linker_options(const char *arg, WasmLinkerOptions *lopts) {
       case OPT_EXPORT_TABLE:
         lopts->export_table = true;
         break;
+      case OPT_IMPORT_MEMORY:
+        lopts->import_memory = true;
+        break;
+      case OPT_IMPORT_TABLE:
+        lopts->import_table = true;
+        break;
       }
       return;
     }
@@ -526,6 +541,7 @@ static void parse_options(int argc, char *argv[], Options *opts) {
         const char *arg = argv[optind - 1];
         if (strncmp(arg, "-Wl,", 4) == 0) {
           parse_linker_options(arg + 4, &opts->linker_opts);
+          break;
         }
       }

diff --git a/src/wcc/wasm_linker.c b/src/wcc/wasm_linker.c
--- a/src/wcc/wasm_linker.c
+++ b/src/wcc/wasm_linker.c
@@ -504,10 +504,12 @@ static void renumber_indirect_functions(WasmLinker *linker) {
     }
   }

+  uint32_t table_base = linker->options.table_base > 0
+      ? linker->options.table_base : INDIRECT_FUNCTION_TABLE_START_INDEX;
   Vector *indirect_functions = linker->indirect_functions;
   for (int i = 0; i < indirect_functions->len; ++i) {
     SymbolInfo *sym = indirect_functions->data[i];
-    sym->func.indirect_index = i + INDIRECT_FUNCTION_TABLE_START_INDEX;
+    sym->func.indirect_index = i + table_base;
   }
 }

@@ -664,6 +666,28 @@ static void out_import_section(WasmLinker *linker) {
     ++imports_count;
   }

+  if (linker->options.import_memory) {
+    const char *mod = linker->options.import_module_name;
+    data_string(&imports_section, mod, strlen(mod));
+    data_string(&imports_section, "memory", 6);
+    data_push(&imports_section, IMPORT_MEMORY);
+    data_push(&imports_section, 0x00);  // limits: min only
+    data_uleb128(&imports_section, -1, 1);  // min 1 page
+    ++imports_count;
+  }
+
+  if (linker->options.import_table) {
+    const char *mod = linker->options.import_module_name;
+    const Name *tname = linker->indirect_function_table_name;
+    data_string(&imports_section, mod, strlen(mod));
+    data_string(&imports_section, tname->chars, tname->bytes);
+    data_push(&imports_section, IMPORT_TABLE);
+    data_push(&imports_section, WT_FUNCREF);
+    data_push(&imports_section, 0x00);  // limits: min only
+    data_uleb128(&imports_section, -1, 0);  // min 0 entries
+    ++imports_count;
+  }
+
   if (imports_count > 0) {
@@ -729,18 +753,21 @@ static inline bool funcref_table_exist(WasmLinker *linker) {
 static void out_table_section(WasmLinker *linker) {
+  if (linker->options.import_table)
+    return;
   Vector *indirect_functions = linker->indirect_functions;
   if (indirect_functions->len == 0 && !funcref_table_exist(linker))
     return;

+  uint32_t table_base = linker->options.table_base > 0
+      ? linker->options.table_base : INDIRECT_FUNCTION_TABLE_START_INDEX;
   DataStorage table_section;
   data_init(&table_section);
   data_open_chunk(&table_section);
   data_leb128(&table_section, -1, 1);  // num tables
   data_push(&table_section, WT_FUNCREF);
   data_push(&table_section, 0x00);  // limits: flags
-  data_leb128(&table_section, -1,
-              INDIRECT_FUNCTION_TABLE_START_INDEX + indirect_functions->len);  // initial
+  data_leb128(&table_section, -1, table_base + indirect_functions->len);  // initial
   data_close_chunk(&table_section, -1);

   fputc(SEC_TABLE, linker->ofp);
@@ -748,6 +775,8 @@ static void out_table_section(WasmLinker *linker) {
 }

 static void out_memory_section(WasmLinker *linker) {
+  if (linker->options.import_memory)
+    return;
   DataStorage memory_section;
@@ -852,7 +881,7 @@ static void out_export_section(WasmLinker *linker, Table *exports) {
     ++num_exports;
   }
-  {  // WASI requires `memory` export.
+  if (!linker->options.import_memory) {  // WASI requires `memory` export.
     static const char name[] = "memory";
@@ -885,11 +914,14 @@ static void out_elems_section(WasmLinker *linker) {
   data_init(&elems_section);
   data_open_chunk(&elems_section);

+  uint32_t table_base = linker->options.table_base > 0
+      ? linker->options.table_base : INDIRECT_FUNCTION_TABLE_START_INDEX;
+
   // Enumerate imported functions.
   data_leb128(&elems_section, -1, 1);  // num elem segments
   data_leb128(&elems_section, -1, 0);  // segment flags
   data_push(&elems_section, OP_I32_CONST);
-  data_leb128(&elems_section, -1, INDIRECT_FUNCTION_TABLE_START_INDEX);  // start index
+  data_leb128(&elems_section, -1, table_base);  // start index
   data_push(&elems_section, OP_END);
```
