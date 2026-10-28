import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.DataIterator;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.FunctionManager;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;
import ghidra.program.model.symbol.ReferenceManager;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolIterator;
import ghidra.program.model.symbol.SymbolTable;
import ghidra.program.util.DefinedDataIterator;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashSet;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;

public class PublicShellFacts extends GhidraScript {

    private static final String[][] CATEGORIES = {
        {"menu", "TMainMenu", "TPopupMenu", "TUiAction", "TUiActionList", "TActionMainMenuBar",
            "TSESSIONACTIONS", "THOMEACTIONS", "TBASEACTIONS", "New %0:s Session",
            "Close All Windows", "Close Other Tabs", "Close Window", "Preferences"},
        {"toolbar", "Toolbar", "ToolBar", "TOOLBAR", "TTBCustomize", "Icons Only",
            "Icons and Text", "Hide Toolbar", "TToolButton"},
        {"tab", "Close Tab", "New Tab", "Move Tab", "HideSingleTabBar", "ShowCaptions",
            "NewTabNext", "CloseTabCanCloseWindow", "TTabSet", "TabControl"},
        {"statusbar", "StatusBar", "TStatusPanel", "msctls_statusbar32", "Status Bar"},
        {"dock_layout", "TTBDock", "TDock", "Dock", "GET.WINDOW", "GET.WORKSPACE",
            "WINDOW.TITLE", "WindowPlacement", "SetWindowPlacement", "Layout"},
        {"session", "TSESSIONFRAME", "TSESSIONVIEWFRAME", "THOMEVIEWFRAME", "TWORKSPACEMANAGERDIALOG",
            "Workspace", "Frequent sessions", "TSessionFolder", "New session", "New Session",
            "Save Workspace", "Load Workspace", "Manage Workspaces"},
        {"prefs", "TBcPrefs", "TPROGOPTIONSDIALOG", "TOPTIONSFRAME", "Program Options",
            "EscClose", "BinaryCompareBufSize", "ComparisonPriority", "Tweaks",
            "Colors and Fonts", "Startup", "Tabs"},
        {"window", "TMainForm", "BCompare", "Beyond Compare Waiter", "TApplication", "WindowProc"}
    };

    private static final String[] APIS = {
        "SetWindowPlacement", "GetWindowPlacement", "SetWindowPos", "CreateMenu",
        "CreatePopupMenu", "InsertMenuW", "InsertMenuItemW", "AppendMenuW", "ModifyMenuW",
        "TrackPopupMenuExW", "TrackPopupMenu", "DrawMenuBar", "SetWindowTextW", "SetWindowTextA",
        "CreateWindowExW", "CreateWindowExA", "RegisterClassExW", "RegisterClassW",
        "LoadImageW", "LoadIconW", "LoadCursorW", "SendMessageW", "SendMessageA",
        "BeginDeferWindowPos", "DeferWindowPos", "EndDeferWindowPos", "MoveWindow", "ShowWindow",
        "GetSystemMetrics", "SystemParametersInfoW", "DestroyMenu", "GetMenu", "SetMenu",
        "GetSubMenu", "EnableMenuItem", "CheckMenuItem", "GetMenuItemCount", "GetMenuItemInfoW",
        "SetMenuItemInfoW", "DefWindowProcW", "CallWindowProcW", "CreateDialogIndirectParamW",
        "DialogBoxIndirectParamW", "LoadBitmap", "LoadStringW"
    };

    private static final long[] FIXED_ADDRS = {
        0x006a7c24L, 0x006a767cL, 0x006a79a8L, 0x008fb7a4L, 0x008fc2ecL,
        0x0090513cL, 0x009ece84L, 0x00696ee8L, 0x00694bb0L, 0x00505958L,
        0x00db17a0L, 0x00dfdff8L, 0x00de59a4L, 0x00deb338L, 0x00dece2cL, 0x00def7bcL
    };

    private static final int MAX_XREFS_PER_STRING = 40;
    private static final int MAX_TEXT = 240;
    private static final int MAX_DECOMP = 170;
    private static final long DECOMP_BUDGET_MS = 25L * 60L * 1000L;

    private File outDir;
    private FunctionManager fm;
    private ReferenceManager rm;
    private final Map<Long, Set<String>> funcSources = new TreeMap<>();

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            printerr("usage: PublicShellFacts.java <output-dir>");
            return;
        }
        outDir = new File(args[0]);
        if (!outDir.isDirectory()) {
            printerr("output dir missing: " + outDir);
            return;
        }
        fm = currentProgram.getFunctionManager();
        rm = currentProgram.getReferenceManager();
        long started = System.currentTimeMillis();
        int stringCount = scanStrings();
        int apiHitCount = scanApis();
        decompileTargets();
        writeStats(stringCount, apiHitCount, started);
        println("PublicShellFacts done");
    }

    private String categorize(String text) {
        String lower = text.toLowerCase();
        for (String[] cat : CATEGORIES) {
            for (int i = 1; i < cat.length; i++) {
                if (lower.contains(cat[i].toLowerCase())) {
                    return cat[0];
                }
            }
        }
        return null;
    }

    private String clean(String text) {
        if (text == null) {
            return "";
        }
        String t = text.replace('\t', ' ').replace("\r", "\\r").replace("\n", "\\n");
        if (t.length() > MAX_TEXT) {
            t = t.substring(0, MAX_TEXT) + "...";
        }
        return t;
    }

    private String blockName(Address addr) {
        try {
            if (currentProgram.getMemory().getBlock(addr) != null) {
                return currentProgram.getMemory().getBlock(addr).getName();
            }
        } catch (Exception e) {
            // keep unknown block name
        }
        return "?";
    }

    private int scanStrings() throws Exception {
        File stringsFile = new File(outDir, "shell_strings.tsv");
        File xrefFile = new File(outDir, "string_xrefs.tsv");
        int scanned = 0;
        int matched = 0;
        try (PrintWriter strings = newPrintWriter(stringsFile);
             PrintWriter xrefs = newPrintWriter(xrefFile)) {
            strings.println("address\tblock\tcategory\ttext");
            xrefs.println("string_addr\tblock\tcategory\ttext\tref_type\tfrom_addr\tfunc_addr\tfunc_name");
            DataIterator it = DefinedDataIterator.definedStrings(currentProgram);
            while (it.hasNext()) {
                monitor.checkCancelled();
                Data data = it.next();
                String text = null;
                Object value = data.getValue();
                if (value instanceof String) {
                    text = (String) value;
                } else if (data.hasStringValue()) {
                    text = data.getDefaultValueRepresentation();
                }
                if (text == null || text.length() < 3) {
                    continue;
                }
                scanned++;
                String category = categorize(text);
                if (category == null) {
                    continue;
                }
                matched++;
                Address addr = data.getAddress();
                String block = blockName(addr);
                String safe = clean(text);
                strings.println(addr + "\t" + block + "\t" + category + "\t" + safe);
                int xrefCount = 0;
                ReferenceIterator refs = rm.getReferencesTo(addr);
                while (refs.hasNext() && xrefCount < MAX_XREFS_PER_STRING) {
                    Reference ref = refs.next();
                    Address from = ref.getFromAddress();
                    Function f = fm.getFunctionContaining(from);
                    if (f != null && !f.isExternal()) {
                        String funcAddr = f.getEntryPoint().toString();
                        xrefs.println(addr + "\t" + block + "\t" + category + "\t" + safe + "\t"
                            + ref.getReferenceType() + "\t" + from + "\t" + funcAddr + "\t" + f.getName());
                        addFuncSource(f, "str:" + category + ":" + safe.substring(0, Math.min(40, safe.length())));
                        xrefCount++;
                    }
                }
            }
        }
        println("strings scanned=" + scanned + " matched=" + matched);
        return scanned;
    }

    private int scanApis() throws Exception {
        Set<String> apiSet = new LinkedHashSet<>();
        for (String api : APIS) {
            apiSet.add(api.toLowerCase());
        }
        File thunkFile = new File(outDir, "api_thunks.tsv");
        File callerFile = new File(outDir, "api_callers.tsv");
        int hits = 0;
        try (PrintWriter thunks = newPrintWriter(thunkFile);
             PrintWriter callers = newPrintWriter(callerFile)) {
            thunks.println("api\tkind\taddr");
            callers.println("api\tkind\tsite_addr\tfunc_addr\tfunc_name");
            FunctionIterator funcs = fm.getFunctions(true);
            while (funcs.hasNext()) {
                monitor.checkCancelled();
                Function f = funcs.next();
                if (!f.isThunk()) {
                    continue;
                }
                Function target = f.getThunkedFunction(false);
                if (target == null || !apiSet.contains(target.getName().toLowerCase())) {
                    continue;
                }
                thunks.println(target.getName() + "\tthunk\t" + f.getEntryPoint());
                ReferenceIterator refs = rm.getReferencesTo(f.getEntryPoint());
                while (refs.hasNext()) {
                    Reference ref = refs.next();
                    Function caller = fm.getFunctionContaining(ref.getFromAddress());
                    if (caller != null && !caller.isExternal()) {
                        callers.println(target.getName() + "\tthunk-call\t" + ref.getFromAddress()
                            + "\t" + caller.getEntryPoint() + "\t" + caller.getName());
                        addFuncSource(caller, "api:" + target.getName());
                        hits++;
                    }
                }
            }
            SymbolTable st = currentProgram.getSymbolTable();
            SymbolIterator syms = st.getAllSymbols(true);
            while (syms.hasNext()) {
                monitor.checkCancelled();
                Symbol sym = syms.next();
                String name = sym.getName();
                String matchedApi = null;
                for (String api : APIS) {
                    if (name.contains(api)) {
                        matchedApi = api;
                        break;
                    }
                }
                if (matchedApi == null) {
                    continue;
                }
                Address addr = sym.getAddress();
                if (addr == null || addr.isExternalAddress()) {
                    continue;
                }
                thunks.println(matchedApi + "\tsymbol:" + name + "\t" + addr);
                ReferenceIterator refs = rm.getReferencesTo(addr);
                while (refs.hasNext()) {
                    Reference ref = refs.next();
                    Function caller = fm.getFunctionContaining(ref.getFromAddress());
                    if (caller != null && !caller.isExternal()) {
                        callers.println(matchedApi + "\tsymbol-ref:" + name + "\t" + ref.getFromAddress()
                            + "\t" + caller.getEntryPoint() + "\t" + caller.getName());
                        addFuncSource(caller, "api:" + matchedApi);
                        hits++;
                    }
                }
            }
        }
        println("api caller hits=" + hits);
        return hits;
    }

    private void decompileTargets() throws Exception {
        Map<Long, String> ordered = new TreeMap<>();
        for (long fixed : FIXED_ADDRS) {
            Address addr = currentProgram.getAddressFactory().getDefaultAddressSpace().getAddress(fixed);
            Function f = fm.getFunctionAt(addr);
            if (f == null) {
                f = fm.getFunctionContaining(addr);
            }
            if (f != null && !f.isExternal()) {
                ordered.put(f.getEntryPoint().getOffset(), f.getName());
                addFuncSource(f, "fixed:20261018-report");
            }
        }
        for (Long addr : funcSources.keySet()) {
            ordered.putIfAbsent(addr, "FUN_" + Long.toHexString(addr));
        }
        File decompFile = new File(outDir, "decomp_shell.out");
        File mapFile = new File(outDir, "func_sources.tsv");
        DecompInterface ifc = new DecompInterface();
        ifc.openProgram(currentProgram);
        long decompStart = System.currentTimeMillis();
        int done = 0;
        try (PrintWriter decomp = newPrintWriter(decompFile);
             PrintWriter map = newPrintWriter(mapFile)) {
            map.println("func_addr\tfunc_name\tsources");
            for (Map.Entry<Long, String> entry : ordered.entrySet()) {
                monitor.checkCancelled();
                if (done >= MAX_DECOMP) {
                    decomp.println("==== SKIPPED remaining functions: cap reached ====");
                    break;
                }
                if (System.currentTimeMillis() - decompStart > DECOMP_BUDGET_MS) {
                    decomp.println("==== SKIPPED remaining functions: time budget reached ====");
                    break;
                }
                Address addr = currentProgram.getAddressFactory().getDefaultAddressSpace().getAddress(entry.getKey());
                Function f = fm.getFunctionAt(addr);
                if (f == null) {
                    continue;
                }
                Set<String> sources = funcSources.getOrDefault(entry.getKey(), Set.of());
                map.println(f.getEntryPoint() + "\t" + f.getName() + "\t" + String.join(" | ", sources));
                decomp.println("==== FUNC " + f.getEntryPoint() + " " + f.getName()
                    + " size=" + f.getBody().getNumAddresses() + " sources=" + String.join(" | ", sources) + " ====");
                try {
                    DecompileResults res = ifc.decompileFunction(f, 45, monitor);
                    if (res != null && res.decompileCompleted() && res.getDecompiledFunction() != null) {
                        decomp.println(res.getDecompiledFunction().getC());
                    } else {
                        decomp.println("<<decompile failed or incomplete>>");
                    }
                } catch (Exception e) {
                    decomp.println("<<decompile error: " + e.getMessage() + ">>");
                }
                decomp.println();
                done++;
            }
            decomp.println("==== TOTAL decompiled=" + done + " ====");
        } finally {
            ifc.dispose();
        }
        println("decompiled=" + done);
    }

    private void writeStats(int stringCount, int apiHits, long started) throws Exception {
        File statsFile = new File(outDir, "stats.txt");
        try (PrintWriter stats = newPrintWriter(statsFile)) {
            stats.println("program=" + currentProgram.getName());
            stats.println("language=" + currentProgram.getLanguageID());
            stats.println("compiler=" + currentProgram.getCompilerSpec().getCompilerSpecID());
            stats.println("image_base=" + currentProgram.getImageBase());
            stats.println("functions=" + fm.getFunctionCount());
            stats.println("defined_strings_scanned=" + stringCount);
            stats.println("api_caller_hits=" + apiHits);
            stats.println("candidate_functions=" + funcSources.size());
            stats.println("script_elapsed_ms=" + (System.currentTimeMillis() - started));
        }
    }

    private void addFuncSource(Function f, String source) {
        funcSources.computeIfAbsent(f.getEntryPoint().getOffset(), k -> new LinkedHashSet<>()).add(source);
    }

    private PrintWriter newPrintWriter(File file) throws Exception {
        return new PrintWriter(new OutputStreamWriter(new FileOutputStream(file), StandardCharsets.UTF_8));
    }
}
