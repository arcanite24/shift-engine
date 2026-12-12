// Batch-export symbols, call graph, RTTI vtables, ASCII/UTF-16 string xrefs,
// and decompiled C++ pseudocode from a local Ghidra project into
// `.local/truth/<game>/code/exports/<program>/ghidra/<run>/` (SPVA-07 / SPVA-12).
//
// Run headlessly via `tools/parity/export-decomp.py`:
//   analyzeHeadless <projDir> <projName> -process <program> -noanalysis -readOnly
//     -scriptPath tools/parity/ghidra
//     -preScript FixXenonProgram.java
//     -postScript ExportDecomp.java <outDir> <mode> [filter|-] [classesJsonPath]
//
// Modes:
//   index  - export symbols.json + callgraph.json + vtables.json +
//            strings_xrefs.json + export_summary.json only (~5-15s)
//   named  - index + decompile genuinely named functions, plate-annotated
//            functions, and vtable-referenced methods
//   filter - index + decompile functions matching substring/hex/class <filter>
//   all    - index + decompile ALL non-thunk functions (including sub_* leaves)
//            into vtable_<Class>.c and 256 KB addr_<slice>.c files (< 2 MB each)
//@category ShiftParity

import java.io.BufferedWriter;
import java.io.File;
import java.io.IOException;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;
import java.util.concurrent.Callable;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.atomic.AtomicInteger;

import com.google.gson.JsonArray;
import com.google.gson.JsonElement;
import com.google.gson.JsonObject;
import com.google.gson.JsonParser;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressIterator;
import ghidra.program.model.address.AddressRange;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.DataIterator;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.FunctionManager;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolIterator;

public class ExportDecomp extends GhidraScript {

  // 256 KB address slices keep every non-vtable .c file compact (< 2 MB).
  private static final long ADDR_SLICE_MASK = ~0x3FFFFL;
  // Soft cap below 2 MB (2,097,152 bytes) so no single .c file ever balloons.
  private static final int MAX_BUCKET_BYTES = 1_800_000;
  // Functions referenced by > 20 distinct vtables (e.g. _purecall, empty stub)
  // are treated as shared stubs and placed in addr_<slice>.c instead of a
  // single arbitrary class file.
  private static final int SHARED_VTABLE_SLOT_THRESHOLD = 20;

  private static final class VtableEntry {
    long addr;
    String className;
    List<String> bases = new ArrayList<>();
    int offsetInClass;
    String source;
    List<Long> slots = new ArrayList<>();
  }

  private static final class DecompItem {
    final long addr;
    final String bucket;
    final String block;
    final int haltBaddataCount;

    DecompItem(long addr, String bucket, String block, int haltBaddataCount) {
      this.addr = addr;
      this.bucket = bucket;
      this.block = block;
      this.haltBaddataCount = haltBaddataCount;
    }
  }

  private static String jstr(String s) {
    if (s == null) return "\"\"";
    StringBuilder sb = new StringBuilder(s.length() + 8);
    sb.append('"');
    for (int i = 0; i < s.length(); i++) {
      char c = s.charAt(i);
      switch (c) {
        case '"': sb.append("\\\""); break;
        case '\\': sb.append("\\\\"); break;
        case '\n': sb.append("\\n"); break;
        case '\r': sb.append("\\r"); break;
        case '\t': sb.append("\\t"); break;
        default:
          if (c < 0x20 || c > 0x7E) sb.append(String.format("\\u%04x", (int) c));
          else sb.append(c);
      }
    }
    sb.append('"');
    return sb.toString();
  }

  private static String hex32(long addr) {
    return String.format("0x%08x", addr & 0xFFFFFFFFL);
  }

  private static String sanitizeBucket(String name) {
    if (name == null || name.isEmpty()) return "misc";
    String clean = name.replaceAll("[^A-Za-z0-9_.-]+", "_")
        .replaceAll("_+", "_")
        .replaceAll("^_+|_+$", "");
    if (clean.length() > 64) clean = clean.substring(0, 64);
    return clean.isEmpty() ? "misc" : clean;
  }

  // SPVA-07 / SPVA-12: Treat all auto-generated loader/analyzer/ShiftGlue/millicode
  // prefixes as NOT genuinely named so `named_count` reports human-named symbols
  // (~500-2,500) rather than 49,394 `.pdata` stubs.
  private static boolean isAutoSub(String name) {
    if (name == null || name.isEmpty()) return true;
    return name.startsWith("Function_")
        || name.startsWith("thunk_Function_")
        || name.startsWith("FUN_")
        || name.startsWith("thunk_FUN_")
        || name.startsWith("sub_")
        || name.startsWith("thunk_sub_")
        || name.startsWith("__save")
        || name.startsWith("__rest")
        || name.startsWith("LAB_")
        || name.startsWith("Ordinal_")
        || name.startsWith("thunk_EXT_")
        || name.startsWith("EXT_FUN_");
  }

  private static boolean isXenonVmx128Language(String langId) {
    if (langId == null) return false;
    String low = langId.toLowerCase(Locale.ROOT);
    return low.contains("xenon") || low.contains("vmx128");
  }

  private static int countOccurrences(String haystack, String needle) {
    if (haystack == null || haystack.isEmpty()) return 0;
    int count = 0;
    int idx = 0;
    while ((idx = haystack.indexOf(needle, idx)) >= 0) {
      count++;
      idx += needle.length();
    }
    return count;
  }

  private static long parseHexAddr(String s) {
    if (s == null) return -1L;
    String t = s.trim();
    if (t.startsWith("0x") || t.startsWith("0X")) t = t.substring(2);
    if (t.isEmpty()) return -1L;
    try {
      return Long.parseUnsignedLong(t, 16);
    } catch (NumberFormatException e) {
      return -1L;
    }
  }

  private boolean isExecutableCodeAddr(Memory mem, long addrVal, Set<Long> funcStarts) {
    if (funcStarts.contains(addrVal)) return true;
    Address a = toAddr(addrVal);
    MemoryBlock blk = mem.getBlock(a);
    if (blk == null || !blk.isExecute()) return false;
    return currentProgram.getListing().getInstructionAt(a) != null;
  }

  private List<Long> scanVtableSlots(Memory mem, long vtableAddr, Set<Long> funcStarts, int maxSlots) {
    List<Long> slots = new ArrayList<>();
    byte[] buf = new byte[4];
    for (int idx = 0; idx < maxSlots; idx++) {
      long ptrAddr = vtableAddr + (idx * 4L);
      Address a = toAddr(ptrAddr);
      MemoryBlock blk = mem.getBlock(a);
      if (blk == null || blk.isExecute()) break;
      try {
        if (mem.getBytes(a, buf) != 4) break;
      } catch (Exception e) {
        break;
      }
      long target = ((buf[0] & 0xFFL) << 24)
          | ((buf[1] & 0xFFL) << 16)
          | ((buf[2] & 0xFFL) << 8)
          | (buf[3] & 0xFFL);
      if (target == 0L || !isExecutableCodeAddr(mem, target, funcStarts)) {
        break;
      }
      // Stop if another distinct vtable label starts here (after slot 0).
      if (idx > 0) {
        Symbol sym = getSymbolAt(a);
        if (sym != null && (sym.getName().startsWith("vtable_") || sym.getName().startsWith("??_7"))) {
          break;
        }
      }
      slots.add(target);
    }
    return slots;
  }

  private Map<Long, VtableEntry> collectVtables(File classesJsonFile, Set<Long> funcStarts) {
    Map<Long, VtableEntry> vtables = new TreeMap<>();
    Memory mem = currentProgram.getMemory();

    // Source 1: classes.json (authoritative RTTI class names, base lists, slots).
    if (classesJsonFile != null && classesJsonFile.isFile()) {
      int loaded = 0;
      try (InputStreamReader reader = new InputStreamReader(
          new FileInputStream(classesJsonFile), StandardCharsets.UTF_8)) {
        JsonElement root = JsonParser.parseReader(reader);
        if (root != null && root.isJsonArray()) {
          for (JsonElement el : root.getAsJsonArray()) {
            if (!el.isJsonObject()) continue;
            JsonObject obj = el.getAsJsonObject();
            String vtStr = obj.has("vtable") ? obj.get("vtable").getAsString() : null;
            String clsName = obj.has("class") ? obj.get("class").getAsString() : null;
            long vtAddr = parseHexAddr(vtStr);
            if (vtAddr < 0 || clsName == null || clsName.isEmpty()) continue;
            // Verify vtable address exists in this program's memory image.
            if (mem.getBlock(toAddr(vtAddr)) == null) continue;

            VtableEntry ve = new VtableEntry();
            ve.addr = vtAddr;
            ve.className = clsName;
            ve.offsetInClass = obj.has("offset_in_class") ? obj.get("offset_in_class").getAsInt() : 0;
            ve.source = "classes.json";
            if (obj.has("bases") && obj.get("bases").isJsonArray()) {
              JsonArray ba = obj.getAsJsonArray("bases");
              for (JsonElement b : ba) {
                if (b.isJsonPrimitive()) ve.bases.add(b.getAsString());
              }
            }
            if (obj.has("slots") && obj.get("slots").isJsonArray()) {
              JsonArray sa = obj.getAsJsonArray("slots");
              for (JsonElement s : sa) {
                if (!s.isJsonPrimitive()) continue;
                long saVal = parseHexAddr(s.getAsString());
                if (saVal >= 0) ve.slots.add(saVal);
              }
            }
            if (ve.slots.isEmpty()) {
              ve.slots.addAll(scanVtableSlots(mem, vtAddr, funcStarts, 512));
            }
            vtables.put(vtAddr, ve);
            loaded++;
          }
        }
        println("[ExportDecomp] loaded " + loaded + " vtables from " + classesJsonFile.getName());
      } catch (Exception e) {
        printerr("[ExportDecomp] failed reading classes.json (" + classesJsonFile + "): " + e.getMessage());
      }
    }

    // Source 2: Ghidra vtable symbols (vtable_*, ??_7*) not already covered.
    int symAdded = 0;
    SymbolIterator sit = currentProgram.getSymbolTable().getAllSymbols(true);
    while (sit.hasNext()) {
      if (monitor.isCancelled()) break;
      Symbol sym = sit.next();
      String sname = sym.getName();
      if (!sname.startsWith("vtable_") && !sname.startsWith("??_7")) continue;
      long vtAddr = sym.getAddress().getOffset();
      if (vtables.containsKey(vtAddr)) continue;
      List<Long> slots = scanVtableSlots(mem, vtAddr, funcStarts, 512);
      if (slots.isEmpty()) continue;

      VtableEntry ve = new VtableEntry();
      ve.addr = vtAddr;
      if (sname.startsWith("vtable_")) {
        ve.className = sname.substring("vtable_".length());
      } else {
        ve.className = sname;
      }
      ve.offsetInClass = 0;
      ve.source = "ghidra_symbol";
      ve.slots.addAll(slots);
      vtables.put(vtAddr, ve);
      symAdded++;
    }

    // Source 3: Referenced .rdata pointer tables (essential for TU4 / games without classes.json).
    int rdataAdded = 0;
    AddressSet rdataSet = new AddressSet();
    for (MemoryBlock blk : mem.getBlocks()) {
      String bn = blk.getName().toLowerCase(Locale.ROOT);
      if (bn.contains("rdata") || bn.contains("rodata")) {
        rdataSet.add(blk.getStart(), blk.getEnd());
      }
    }
    int minSlots = vtables.isEmpty() ? 2 : 3;
    Set<Long> coveredSlotAddrs = new HashSet<>();
    for (VtableEntry ve : vtables.values()) {
      for (int i = 0; i < ve.slots.size(); i++) {
        coveredSlotAddrs.add(ve.addr + (i * 4L));
      }
    }
    AddressIterator refDestIt = currentProgram.getReferenceManager()
        .getReferenceDestinationIterator(rdataSet, true);
    while (refDestIt.hasNext()) {
      if (monitor.isCancelled()) break;
      Address dest = refDestIt.next();
      long vtAddr = dest.getOffset();
      if ((vtAddr & 3L) != 0) continue;
      if (vtables.containsKey(vtAddr) || coveredSlotAddrs.contains(vtAddr)) continue;
      List<Long> slots = scanVtableSlots(mem, vtAddr, funcStarts, 256);
      if (slots.size() < minSlots) continue;

      VtableEntry ve = new VtableEntry();
      ve.addr = vtAddr;
      Symbol sym = getSymbolAt(dest);
      ve.className = (sym != null && !sym.getName().startsWith("DAT_") && !sym.getName().startsWith("PTR_"))
          ? sym.getName()
          : String.format("vtable_%08x", vtAddr & 0xFFFFFFFFL);
      ve.offsetInClass = 0;
      ve.source = "rdata_scan";
      ve.slots.addAll(slots);
      vtables.put(vtAddr, ve);
      for (int i = 0; i < slots.size(); i++) {
        coveredSlotAddrs.add(vtAddr + (i * 4L));
      }
      rdataAdded++;
    }

    println("[ExportDecomp] vtables total=" + vtables.size()
        + " (ghidra_symbol=" + symAdded + ", rdata_scan=" + rdataAdded + ")");
    return vtables;
  }

  // Decode an untyped UTF-16BE, UTF-16LE, or ASCII string at `addr` in memory.
  // Returns {encoding, text} or null if bytes do not look like a valid string.
  private static String[] probeRawString(Memory mem, Address addr) {
    byte[] buf = new byte[324];
    int got;
    try {
      got = mem.getBytes(addr, buf);
    } catch (Exception e) {
      return null;
    }
    if (got < 4) return null;

    // 1. Check UTF-16BE (common on big-endian Xbox 360 PowerPC: 0x00, printable ASCII).
    if (got >= 10 && buf[0] == 0 && buf[1] >= 0x20 && buf[1] <= 0x7E) {
      StringBuilder sb = new StringBuilder();
      int alnum = 0;
      boolean terminated = false;
      for (int i = 0; i + 1 < got; i += 2) {
        int hi = buf[i] & 0xFF;
        int lo = buf[i + 1] & 0xFF;
        if (hi == 0 && lo == 0) {
          terminated = true;
          break;
        }
        if (hi != 0 || (lo < 0x20 && lo != '\t' && lo != '\n' && lo != '\r') || lo > 0x7E) {
          return null;
        }
        char c = (char) lo;
        if (Character.isLetterOrDigit(c)) alnum++;
        sb.append(c);
        if (sb.length() > 160) break;
      }
      if (terminated && sb.length() >= 4 && sb.length() <= 160 && alnum >= 2) {
        return new String[] { "utf-16be", sb.toString() };
      }
    }

    // 2. Check UTF-16LE (occasional little-endian tables/resources: printable ASCII, 0x00).
    if (got >= 10 && buf[0] >= 0x20 && buf[0] <= 0x7E && buf[1] == 0) {
      StringBuilder sb = new StringBuilder();
      int alnum = 0;
      boolean terminated = false;
      for (int i = 0; i + 1 < got; i += 2) {
        int lo = buf[i] & 0xFF;
        int hi = buf[i + 1] & 0xFF;
        if (hi == 0 && lo == 0) {
          terminated = true;
          break;
        }
        if (hi != 0 || (lo < 0x20 && lo != '\t' && lo != '\n' && lo != '\r') || lo > 0x7E) {
          return null;
        }
        char c = (char) lo;
        if (Character.isLetterOrDigit(c)) alnum++;
        sb.append(c);
        if (sb.length() > 160) break;
      }
      if (terminated && sb.length() >= 4 && sb.length() <= 160 && alnum >= 2) {
        return new String[] { "utf-16le", sb.toString() };
      }
    }

    // 3. Fallback: untyped null-terminated ASCII string.
    if (buf[0] >= 0x20 && buf[0] <= 0x7E) {
      StringBuilder sb = new StringBuilder();
      int alnum = 0;
      boolean terminated = false;
      for (int i = 0; i < got; i++) {
        int b = buf[i] & 0xFF;
        if (b == 0) {
          terminated = true;
          break;
        }
        if ((b < 0x20 && b != '\t' && b != '\n' && b != '\r') || b > 0x7E) {
          return null;
        }
        char c = (char) b;
        if (Character.isLetterOrDigit(c)) alnum++;
        sb.append(c);
        if (sb.length() > 160) break;
      }
      if (terminated && sb.length() >= 4 && sb.length() <= 160 && alnum >= 2) {
        return new String[] { "ascii", sb.toString() };
      }
    }
    return null;
  }

  private static String detectDefinedStringEncoding(Data d) {
    if (d == null || d.getDataType() == null) return "ascii";
    String dt = d.getDataType().getName().toLowerCase(Locale.ROOT);
    if (dt.contains("unicode") || dt.contains("utf16") || dt.contains("utf-16") || dt.contains("wchar")) {
      return dt.contains("le") ? "utf-16le" : "utf-16be";
    }
    if (dt.contains("utf32") || dt.contains("utf-32")) return "utf-32";
    return "ascii";
  }

  private DecompInterface openConfiguredDecompiler() {
    DecompInterface ifc = new DecompInterface();
    DecompileOptions opts = new DecompileOptions();
    opts.setRespectReadOnly(true);
    opts.setEliminateUnreachable(true);
    opts.setSimplifyDoublePrecision(true);
    opts.setDefaultTimeout(20);
    ifc.setOptions(opts);
    ifc.toggleCCode(true);
    ifc.toggleSyntaxTree(false);
    if (!ifc.openProgram(currentProgram)) {
      return null;
    }
    return ifc;
  }

  @Override
  public void run() throws Exception {
    String[] args = getScriptArgs();
    if (args.length < 2) {
      printerr("Usage: ExportDecomp.java <outDir> <index|named|filter|all> [filter|-] [classesJsonPath]");
      return;
    }
    File outDir = new File(args[0]);
    String mode = args[1].toLowerCase(Locale.ROOT);
    String filter = (args.length >= 3 && !args[2].equals("-")) ? args[2].toLowerCase(Locale.ROOT) : "";
    File classesJsonFile = (args.length >= 4 && !args[3].isEmpty() && !args[3].equals("-"))
        ? new File(args[3])
        : null;
    File decompDir = new File(outDir, "decomp");
    if (!outDir.isDirectory() && !outDir.mkdirs()) {
      throw new IllegalArgumentException("Cannot create export directory: " + outDir);
    }
    String[] existing = outDir.list();
    if (existing == null || existing.length != 0 || !decompDir.mkdir()) {
      throw new IllegalArgumentException("Export needs a fresh, empty directory: " + outDir);
    }

    String langId = currentProgram.getLanguageID().getIdAsString();
    String cspecId = currentProgram.getCompilerSpec().getCompilerSpecID().getIdAsString();
    boolean hasVmx128 = isXenonVmx128Language(langId);

    println("[ExportDecomp] program=" + currentProgram.getName()
        + " lang=" + langId + " mode=" + mode
        + " filter=" + filter
        + " classes=" + (classesJsonFile != null ? classesJsonFile.getPath() : "<none>"));

    // 1. Collect all functions and build fast lookup maps.
    List<Function> allFuncs = new ArrayList<>();
    Map<Long, Function> funcByAddr = new HashMap<>(90000);
    FunctionManager fm = currentProgram.getFunctionManager();
    FunctionIterator fit = fm.getFunctions(true);
    while (fit.hasNext()) {
      Function fn = fit.next();
      allFuncs.add(fn);
      funcByAddr.put(fn.getEntryPoint().getOffset(), fn);
    }
    println("[ExportDecomp] total functions: " + allFuncs.size());

    // 2. Collect RTTI / Ghidra / .rdata vtables and emit vtables.json.
    Map<Long, VtableEntry> vtables = collectVtables(classesJsonFile, funcByAddr.keySet());

    // Compute per-function vtable reference count and primary RTTI owner class.
    Map<Long, Integer> slotRefCount = new HashMap<>();
    Map<Long, VtableEntry> primaryOwner = new HashMap<>();
    for (VtableEntry ve : vtables.values()) {
      Set<Long> uniqueSlotsInVt = new HashSet<>(ve.slots);
      for (long slotAddr : uniqueSlotsInVt) {
        slotRefCount.merge(slotAddr, 1, Integer::sum);
        VtableEntry cur = primaryOwner.get(slotAddr);
        if (cur == null) {
          primaryOwner.put(slotAddr, ve);
        } else {
          // Prefer primary vtable (offset_in_class == 0), then base-most class
          // (fewest base classes), then lexicographical class name.
          boolean better = false;
          if (ve.offsetInClass == 0 && cur.offsetInClass != 0) {
            better = true;
          } else if ((ve.offsetInClass == 0) == (cur.offsetInClass == 0)) {
            if (ve.bases.size() < cur.bases.size()) {
              better = true;
            } else if (ve.bases.size() == cur.bases.size()
                && ve.className.compareTo(cur.className) < 0) {
              better = true;
            }
          }
          if (better) primaryOwner.put(slotAddr, ve);
        }
      }
    }

    // Assign non-stub vtable functions to their primary owning class bucket.
    Map<Long, String> funcToOwnerClass = new HashMap<>();
    for (Map.Entry<Long, VtableEntry> e : primaryOwner.entrySet()) {
      long fnAddr = e.getKey();
      int refs = slotRefCount.getOrDefault(fnAddr, 0);
      if (refs <= SHARED_VTABLE_SLOT_THRESHOLD) {
        funcToOwnerClass.put(fnAddr, e.getValue().className);
      }
    }
    Set<Long> allVtableFuncAddrs = slotRefCount.keySet();

    // Write vtables.json.
    File vtFile = new File(outDir, "vtables.json");
    try (BufferedWriter vw = new BufferedWriter(
        new OutputStreamWriter(new FileOutputStream(vtFile), StandardCharsets.UTF_8))) {
      vw.write("{\n");
      int vi = 0;
      int vtotal = vtables.size();
      for (VtableEntry ve : vtables.values()) {
        vw.write("  " + jstr(hex32(ve.addr)) + ": {\n");
        vw.write("    \"class_name\": " + jstr(ve.className) + ",\n");
        vw.write("    \"offset_in_class\": " + ve.offsetInClass + ",\n");
        vw.write("    \"source\": " + jstr(ve.source) + ",\n");
        vw.write("    \"bases\": [");
        for (int bi = 0; bi < ve.bases.size(); bi++) {
          if (bi > 0) vw.write(", ");
          vw.write(jstr(ve.bases.get(bi)));
        }
        vw.write("],\n");
        vw.write("    \"slots\": [\n");
        for (int si = 0; si < ve.slots.size(); si++) {
          long sa = ve.slots.get(si);
          Function targetFn = funcByAddr.get(sa);
          String targetName = targetFn != null ? targetFn.getName() : "";
          vw.write("      {\"idx\": " + si
              + ", \"offset\": " + jstr(String.format("0x%x", si * 4))
              + ", \"addr\": " + jstr(hex32(sa))
              + ", \"name\": " + jstr(targetName) + "}");
          if (si + 1 < ve.slots.size()) vw.write(",");
          vw.write("\n");
        }
        vw.write("    ]\n  }");
        if (++vi < vtotal) vw.write(",");
        vw.write("\n");
      }
      vw.write("}\n");
    }
    println("[ExportDecomp] wrote vtables.json (" + vtables.size() + " vtables, "
        + allVtableFuncAddrs.size() + " unique slot funcs, "
        + funcToOwnerClass.size() + " class-owned)");

    // 3. Write symbols.json & callgraph.json.
    File symFile = new File(outDir, "symbols.json");
    File cgFile = new File(outDir, "callgraph.json");
    int namedCount = 0;
    int plateCount = 0;
    for (Function fn : allFuncs) {
      if (!isAutoSub(fn.getName())) namedCount++;
      String p = getPlateComment(fn.getEntryPoint());
      if (p != null && !p.isEmpty()) plateCount++;
    }

    try (BufferedWriter sw = new BufferedWriter(
             new OutputStreamWriter(new FileOutputStream(symFile), StandardCharsets.UTF_8));
         BufferedWriter cw = new BufferedWriter(
             new OutputStreamWriter(new FileOutputStream(cgFile), StandardCharsets.UTF_8))) {
      sw.write("{\n  \"program\": " + jstr(currentProgram.getName())
          + ",\n  \"language_id\": " + jstr(langId)
          + ",\n  \"compiler_spec\": " + jstr(cspecId)
          + ",\n  \"vmx128_supported\": " + (hasVmx128 ? "true" : "false")
          + ",\n  \"count\": " + allFuncs.size()
          + ",\n  \"named_count\": " + namedCount
          + ",\n  \"plate_count\": " + plateCount
          + ",\n  \"vtable_func_count\": " + allVtableFuncAddrs.size()
          + ",\n  \"functions\": [\n");
      cw.write("{\n");
      boolean firstCg = true;
      for (int i = 0; i < allFuncs.size(); i++) {
        Function fn = allFuncs.get(i);
        long offset = fn.getEntryPoint().getOffset();
        String addr = fn.getEntryPoint().toString();
        String name = fn.getName();
        String ns = fn.getParentNamespace() != null ? fn.getParentNamespace().getName(true) : "";
        long size = fn.getBody().getNumAddresses();
        boolean isNamed = !isAutoSub(name);
        boolean isThunk = fn.isThunk();
        String ownerClass = funcToOwnerClass.getOrDefault(offset, "");
        String plate = getPlateComment(fn.getEntryPoint());
        if (plate != null && plate.length() > 240) plate = plate.substring(0, 240);

        sw.write("    {\"addr\": " + jstr(addr)
            + ", \"name\": " + jstr(name)
            + ", \"ns\": " + jstr(ns)
            + ", \"size\": " + size
            + ", \"named\": " + (isNamed ? "true" : "false")
            + ", \"thunk\": " + (isThunk ? "true" : "false")
            + ", \"vtable_class\": " + jstr(ownerClass)
            + ", \"plate\": " + jstr(plate != null ? plate : "") + "}");
        if (i + 1 < allFuncs.size()) sw.write(",");
        sw.write("\n");

        // Inventory all functions even in index/filter mode. A missing node means a broken
        // snapshot. An empty direct-call list may still have computed calls.
        monitor.checkCancelled();
        Set<Function> callees = fn.getCalledFunctions(monitor);
        Set<Function> callers = fn.getCallingFunctions(monitor);
        if (!firstCg) cw.write(",\n");
        firstCg = false;
        cw.write("  " + jstr(addr) + ": {\"name\": " + jstr(name) + ", \"callers\": [");
        int ci = 0;
        for (Function c : callers) {
          if (ci++ > 0) cw.write(", ");
          cw.write(jstr(c.getEntryPoint().toString()));
        }
        cw.write("], \"callees\": [");
        ci = 0;
        for (Function c : callees) {
          if (ci++ > 0) cw.write(", ");
          cw.write(jstr(c.getEntryPoint().toString()));
        }
        cw.write("], \"body_ranges\": [");
        ci = 0;
        for (AddressRange range : fn.getBody().getAddressRanges()) {
          if (ci++ > 0) cw.write(", ");
          cw.write("[" + jstr(range.getMinAddress().toString()) + ", "
              + jstr(range.getMaxAddress().toString()) + "]");
        }
        cw.write("], \"computed_calls\": [");
        ci = 0;
        InstructionIterator insns = currentProgram.getListing().getInstructions(fn.getBody(), true);
        while (insns.hasNext()) {
          Instruction ins = insns.next();
          if (!ins.getFlowType().isCall() || !ins.getFlowType().isComputed()) continue;
          if (ci++ > 0) cw.write(", ");
          cw.write(jstr(ins.getAddress().toString()));
        }
        cw.write("]}");
      }
      sw.write("  ]\n}\n");
      cw.write("\n}\n");
    }
    println("[ExportDecomp] wrote symbols.json (" + namedCount + " genuinely named / "
        + plateCount + " plate-annotated / " + allFuncs.size() + " total)");

    // 4. Export string literal -> function xref index (ASCII + UTF-16BE + UTF-16LE).
    File strFile = new File(outDir, "strings_xrefs.json");
    int strCount = 0;
    int wideStrCount = 0;
    Set<Long> recordedStrAddrs = new HashSet<>();
    try (BufferedWriter xw = new BufferedWriter(
        new OutputStreamWriter(new FileOutputStream(strFile), StandardCharsets.UTF_8))) {
      xw.write("[\n");
      boolean firstStr = true;

      // Pass 4a: Defined Ghidra string data (ASCII + defined Unicode/UTF-16).
      DataIterator dit = currentProgram.getListing().getDefinedData(true);
      while (dit.hasNext()) {
        if (monitor.isCancelled()) break;
        Data d = dit.next();
        if (!d.hasStringValue()) continue;
        Object val = d.getValue();
        if (val == null) continue;
        String text = val.toString();
        if (text.length() < 4 || text.length() > 160) continue;
        ReferenceIterator refs = currentProgram.getReferenceManager().getReferencesTo(d.getAddress());
        LinkedHashSet<String> fnRefs = new LinkedHashSet<>();
        while (refs.hasNext()) {
          Reference r = refs.next();
          Function f = getFunctionContaining(r.getFromAddress());
          if (f != null) {
            fnRefs.add(f.getEntryPoint().toString() + ":" + f.getName());
          }
        }
        if (fnRefs.isEmpty()) continue;
        String enc = detectDefinedStringEncoding(d);
        if (!enc.equals("ascii")) wideStrCount++;
        recordedStrAddrs.add(d.getAddress().getOffset());
        if (!firstStr) xw.write(",\n");
        firstStr = false;
        strCount++;
        xw.write("  {\"addr\": " + jstr(d.getAddress().toString())
            + ", \"encoding\": " + jstr(enc)
            + ", \"text\": " + jstr(text)
            + ", \"funcs\": [");
        int fi = 0;
        for (String tag : fnRefs) {
          if (fi++ > 0) xw.write(", ");
          xw.write(jstr(tag));
        }
        xw.write("]}");
      }

      // Pass 4b: Referenced untyped UTF-16BE / UTF-16LE / ASCII strings in non-executable data blocks.
      Memory mem = currentProgram.getMemory();
      AddressSet dataSet = new AddressSet();
      for (MemoryBlock blk : mem.getBlocks()) {
        if (!blk.isExecute() && blk.isInitialized()) {
          dataSet.add(blk.getStart(), blk.getEnd());
        }
      }
      AddressIterator refIt = currentProgram.getReferenceManager()
          .getReferenceDestinationIterator(dataSet, true);
      while (refIt.hasNext()) {
        if (monitor.isCancelled()) break;
        Address dest = refIt.next();
        long off = dest.getOffset();
        if (recordedStrAddrs.contains(off)) continue;
        String[] probed = probeRawString(mem, dest);
        if (probed == null) continue;
        ReferenceIterator refs = currentProgram.getReferenceManager().getReferencesTo(dest);
        LinkedHashSet<String> fnRefs = new LinkedHashSet<>();
        while (refs.hasNext()) {
          Reference r = refs.next();
          Function f = getFunctionContaining(r.getFromAddress());
          if (f != null) {
            fnRefs.add(f.getEntryPoint().toString() + ":" + f.getName());
          }
        }
        if (fnRefs.isEmpty()) continue;
        recordedStrAddrs.add(off);
        if (!probed[0].equals("ascii")) wideStrCount++;
        if (!firstStr) xw.write(",\n");
        firstStr = false;
        strCount++;
        xw.write("  {\"addr\": " + jstr(dest.toString())
            + ", \"encoding\": " + jstr(probed[0])
            + ", \"text\": " + jstr(probed[1])
            + ", \"funcs\": [");
        int fi = 0;
        for (String tag : fnRefs) {
          if (fi++ > 0) xw.write(", ");
          xw.write(jstr(tag));
        }
        xw.write("]}");
      }

      xw.write("\n]\n");
    }
    println("[ExportDecomp] wrote strings_xrefs.json (" + strCount + " referenced strings, "
        + wideStrCount + " wide UTF-16)");

    if (mode.equals("index")) {
      writeSummary(outDir, langId, cspecId, hasVmx128, mode, allFuncs.size(), namedCount,
          plateCount, vtables.size(), strCount, wideStrCount, 0, 0, 0, 0, 0, 0);
      return;
    }

    // 5. Select functions to decompile (never dropping sub_* leaf helpers!).
    List<Function> targets = new ArrayList<>();
    for (Function fn : allFuncs) {
      if (fn.isThunk() || fn.isExternal()) continue;
      long offset = fn.getEntryPoint().getOffset();
      String name = fn.getName();
      String addr = fn.getEntryPoint().toString().toLowerCase(Locale.ROOT);
      String plate = getPlateComment(fn.getEntryPoint());
      String plateLow = plate != null ? plate.toLowerCase(Locale.ROOT) : "";
      String ownerClass = funcToOwnerClass.getOrDefault(offset, "");
      String ownerLow = ownerClass.toLowerCase(Locale.ROOT);

      if (mode.equals("named")) {
        if (!isAutoSub(name) || !plateLow.isEmpty() || allVtableFuncAddrs.contains(offset)) {
          targets.add(fn);
        }
      } else if (mode.equals("filter")) {
        if (name.toLowerCase(Locale.ROOT).contains(filter)
            || addr.contains(filter)
            || plateLow.contains(filter)
            || (!ownerLow.isEmpty() && ownerLow.contains(filter))) {
          targets.add(fn);
        }
      } else if (mode.equals("all")) {
        targets.add(fn);
      }
    }
    println("[ExportDecomp] decompiling " + targets.size() + " functions...");

    // 6. Parallel decompilation across worker threads (each with its own DecompInterface).
    int numThreads = Math.min(8, Math.max(2, Runtime.getRuntime().availableProcessors() / 2));
    if (targets.size() < 64) numThreads = 1;
    println("[ExportDecomp] worker threads=" + numThreads);

    AtomicInteger completed = new AtomicInteger(0);
    AtomicInteger okCount = new AtomicInteger(0);
    AtomicInteger failCount = new AtomicInteger(0);
    AtomicInteger haltBaddataFuncs = new AtomicInteger(0);
    AtomicInteger haltBaddataOcc = new AtomicInteger(0);

    Map<String, List<DecompItem>> buckets = new ConcurrentHashMap<>();
    int totalTargets = targets.size();

    if (numThreads == 1) {
      DecompInterface ifc = openConfiguredDecompiler();
      if (ifc == null) {
        printerr("[ExportDecomp] failed to open program in DecompInterface");
        return;
      }
      try {
        for (Function fn : targets) {
          if (monitor.isCancelled()) break;
          decompileOne(ifc, fn, funcToOwnerClass, buckets, okCount, failCount,
              haltBaddataFuncs, haltBaddataOcc);
          int done = completed.incrementAndGet();
          if (done % 500 == 0 || done == totalTargets) {
            println("[ExportDecomp] progress " + done + "/" + totalTargets
                + " (ok=" + okCount.get() + " fail=" + failCount.get()
                + " halt_baddata_funcs=" + haltBaddataFuncs.get() + ")");
          }
        }
      } finally {
        ifc.dispose();
      }
    } else {
      ExecutorService pool = Executors.newFixedThreadPool(numThreads);
      List<Future<Void>> futures = new ArrayList<>();
      final int threads = numThreads;
      for (int t = 0; t < threads; t++) {
        final int tid = t;
        futures.add(pool.submit((Callable<Void>) () -> {
          DecompInterface ifc = openConfiguredDecompiler();
          if (ifc == null) {
            printerr("[ExportDecomp] worker " + tid + " failed to open DecompInterface");
            return null;
          }
          try {
            for (int i = tid; i < totalTargets; i += threads) {
              if (monitor.isCancelled()) break;
              Function fn = targets.get(i);
              decompileOne(ifc, fn, funcToOwnerClass, buckets, okCount, failCount,
                  haltBaddataFuncs, haltBaddataOcc);
              int done = completed.incrementAndGet();
              if (done % 500 == 0 || done == totalTargets) {
                println("[ExportDecomp] progress " + done + "/" + totalTargets
                    + " (ok=" + okCount.get() + " fail=" + failCount.get()
                    + " halt_baddata_funcs=" + haltBaddataFuncs.get() + ")");
              }
            }
          } finally {
            ifc.dispose();
          }
          return null;
        }));
      }
      pool.shutdown();
      for (Future<Void> fut : futures) {
        fut.get();
      }
    }

    if (okCount.get() + failCount.get() != targets.size()) {
      throw new IOException("Worker stopped before decompiling all selected functions");
    }

    // 7. Write deterministic bucketed .c files, splitting any bucket > 1.8 MB
    //    so EVERY output file is guaranteed compact (< 2 MB).
    List<String> sortedBuckets = new ArrayList<>(buckets.keySet());
    Collections.sort(sortedBuckets);
    int filesWritten = 0;
    long maxFileBytes = 0;

    for (String bucketName : sortedBuckets) {
      List<DecompItem> items = buckets.get(bucketName);
      items.sort(Comparator.comparingLong(it -> it.addr));

      int part = 1;
      int idx = 0;
      while (idx < items.size()) {
        String fname = (part == 1) ? (bucketName + ".c") : (bucketName + "_part" + part + ".c");
        File outFile = new File(decompDir, fname);
        int writtenBytes = 0;
        int writtenInPart = 0;
        try (BufferedWriter bw = new BufferedWriter(
            new OutputStreamWriter(new FileOutputStream(outFile), StandardCharsets.UTF_8))) {
          String header = "// Auto-exported from Ghidra (" + currentProgram.getName()
              + ", lang=" + langId + ") for local Shift Parity verification.\n"
              + "// Bucket: " + bucketName + (part > 1 ? (" (part " + part + ")") : "") + "\n\n";
          bw.write(header);
          writtenBytes += header.length();

          while (idx < items.size()) {
            String chunk = items.get(idx).block;
            int chunkBytes = chunk.length();
            if (writtenInPart > 0 && (writtenBytes + chunkBytes) > MAX_BUCKET_BYTES) {
              break;
            }
            bw.write(chunk);
            writtenBytes += chunkBytes;
            writtenInPart++;
            idx++;
          }
        }
        long len = outFile.length();
        if (len > maxFileBytes) maxFileBytes = len;
        filesWritten++;
        part++;
      }
    }

    writeSummary(outDir, langId, cspecId, hasVmx128, mode, allFuncs.size(), namedCount,
        plateCount, vtables.size(), strCount, wideStrCount,
        okCount.get(), failCount.get(), haltBaddataFuncs.get(), haltBaddataOcc.get(),
        filesWritten, maxFileBytes);

    println(String.format(
        "[ExportDecomp] DONE: ok=%d fail=%d files=%d max_file_bytes=%d halt_baddata_funcs=%d halt_baddata_occ=%d",
        okCount.get(), failCount.get(), filesWritten, maxFileBytes,
        haltBaddataFuncs.get(), haltBaddataOcc.get()));
  }

  private void decompileOne(
      DecompInterface ifc,
      Function fn,
      Map<Long, String> funcToOwnerClass,
      Map<String, List<DecompItem>> buckets,
      AtomicInteger okCount,
      AtomicInteger failCount,
      AtomicInteger haltBaddataFuncs,
      AtomicInteger haltBaddataOcc) {
    long offset = fn.getEntryPoint().getOffset();
    String addr = fn.getEntryPoint().toString();
    String name = fn.getName();
    String plate = getPlateComment(fn.getEntryPoint());
    String ownerClass = funcToOwnerClass.get(offset);

    DecompileResults res = ifc.decompileFunction(fn, 20, monitor);
    if (res != null && res.decompileCompleted() && res.getDecompiledFunction() != null) {
      String code = res.getDecompiledFunction().getC();
      int hbd = countOccurrences(code, "halt_baddata(");
      if (hbd > 0) {
        haltBaddataFuncs.incrementAndGet();
        haltBaddataOcc.addAndGet(hbd);
      }

      StringBuilder block = new StringBuilder(code.length() + 200);
      block.append("// =========================================================================\n");
      block.append("// @addr 0x").append(addr)
          .append("  @name ").append(name)
          .append("  @size ").append(fn.getBody().getNumAddresses());
      if (ownerClass != null && !ownerClass.isEmpty()) {
        block.append("  @class ").append(ownerClass);
      }
      if (hbd > 0) {
        block.append("  @halt_baddata ").append(hbd);
      }
      block.append("\n");
      if (plate != null && !plate.isEmpty()) {
        for (String line : plate.split("\n")) {
          block.append("// @note ").append(line).append("\n");
        }
      }
      block.append("// =========================================================================\n");
      block.append(code).append("\n\n");

      String bucket;
      if (ownerClass != null && !ownerClass.isEmpty()) {
        String cleanOwner = sanitizeBucket(ownerClass);
        bucket = cleanOwner.startsWith("vtable_") ? cleanOwner : ("vtable_" + cleanOwner);
      } else {
        bucket = String.format("addr_%08x", (offset & ADDR_SLICE_MASK) & 0xFFFFFFFFL);
      }
      buckets.computeIfAbsent(bucket, k -> Collections.synchronizedList(new ArrayList<>()))
          .add(new DecompItem(offset, bucket, block.toString(), hbd));
      okCount.incrementAndGet();
    } else {
      failCount.incrementAndGet();
    }
  }

  private void writeSummary(
      File outDir,
      String langId,
      String cspecId,
      boolean hasVmx128,
      String mode,
      int totalFuncs,
      int namedCount,
      int plateCount,
      int vtableCount,
      int strCount,
      int wideStrCount,
      int okCount,
      int failCount,
      int haltBaddataFuncs,
      int haltBaddataOcc,
      int filesWritten,
      long maxFileBytes) throws Exception {
    if (monitor.isCancelled()) return;
    File summaryFile = new File(outDir, "export_summary.json");
    try (BufferedWriter bw = new BufferedWriter(
        new OutputStreamWriter(new FileOutputStream(summaryFile), StandardCharsets.UTF_8))) {
      bw.write("{\n");
      bw.write("  \"program\": " + jstr(currentProgram.getName()) + ",\n");
      bw.write("  \"executable_sha256\": " + jstr(currentProgram.getExecutableSHA256()) + ",\n");
      bw.write("  \"loader\": " + jstr(currentProgram.getExecutableFormat()) + ",\n");
      bw.write("  \"language_id\": " + jstr(langId) + ",\n");
      bw.write("  \"compiler_spec\": " + jstr(cspecId) + ",\n");
      bw.write("  \"vmx128_supported\": " + (hasVmx128 ? "true" : "false") + ",\n");
      bw.write("  \"mode\": " + jstr(mode) + ",\n");
      bw.write("  \"total_funcs\": " + totalFuncs + ",\n");
      bw.write("  \"named_funcs\": " + namedCount + ",\n");
      bw.write("  \"plate_annotated_funcs\": " + plateCount + ",\n");
      bw.write("  \"vtables_count\": " + vtableCount + ",\n");
      bw.write("  \"strings_xrefs_count\": " + strCount + ",\n");
      bw.write("  \"wide_strings_xrefs_count\": " + wideStrCount + ",\n");
      bw.write("  \"decompiled_ok\": " + okCount + ",\n");
      bw.write("  \"decompiled_fail\": " + failCount + ",\n");
      bw.write("  \"halt_baddata_funcs\": " + haltBaddataFuncs + ",\n");
      bw.write("  \"halt_baddata_count\": " + haltBaddataOcc + ",\n");
      bw.write("  \"decomp_files\": " + filesWritten + ",\n");
      bw.write("  \"max_file_bytes\": " + maxFileBytes + "\n");
      bw.write("}\n");
    }
  }
}
