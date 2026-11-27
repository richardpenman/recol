// Decompiles every function and writes them, grouped by memory block, under the output dir.
// Also writes functions.tsv (address, name, size, block).  Args: output dir
//@category reCol
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;
import java.util.*;

public class ExportDecomp extends GhidraScript {
    @Override
    public void run() throws Exception {
        File out = new File(getScriptArgs()[0]);
        out.mkdirs();
        DecompInterface di = new DecompInterface();
        di.toggleCCode(true);
        di.openProgram(currentProgram);
        Map<String, PrintWriter> files = new TreeMap<>();
        PrintWriter tsv = new PrintWriter(new File(out, "functions.tsv"));
        tsv.println("address\tname\tbytes\tblock\tdecompiled");
        int n = 0, ok = 0;
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            if (monitor.isCancelled()) break;
            var blk = currentProgram.getMemory().getBlock(f.getEntryPoint());
            String bname = blk == null ? "unknown" : blk.getName().replaceAll("[^A-Za-z0-9_]", "_");
            PrintWriter pw = files.computeIfAbsent(bname, k -> {
                try { return new PrintWriter(new File(out, k + ".c")); } catch (IOException e) { throw new RuntimeException(e); }
            });
            DecompileResults r = di.decompileFunction(f, 60, monitor);
            boolean good = r != null && r.decompileCompleted();
            pw.println("// " + f.getEntryPoint() + " " + f.getName() + " (" + f.getBody().getNumAddresses() + " bytes)");
            pw.println(good ? r.getDecompiledFunction().getC() : "// decompilation failed: " + (r == null ? "" : r.getErrorMessage()));
            tsv.println(f.getEntryPoint() + "\t" + f.getName() + "\t" + f.getBody().getNumAddresses() + "\t" + bname + "\t" + (good ? 1 : 0));
            n++; if (good) ok++;
        }
        for (PrintWriter pw : files.values()) pw.close();
        tsv.close();
        println("functions " + n + " decompiled " + ok);
    }
}
