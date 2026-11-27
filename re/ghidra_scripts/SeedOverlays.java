// Seeds a Ghidra program made from build/viceroy_flat.exe (tools/rtlink.py) with the
// RTLink/Plus overlay thunks: labels each thunk and its target, and creates functions.
// Args: path to viceroy_map.json
//@category reCol
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import java.nio.file.*;
import java.util.regex.*;

public class SeedOverlays extends GhidraScript {
    int segBase;   // Ghidra segment of flat segment 0

    Address addr(int seg, int ofs) {
        SegmentedAddressSpace sp = (SegmentedAddressSpace) currentProgram.getAddressFactory().getDefaultAddressSpace();
        return sp.getAddress(seg + segBase, ofs);
    }

    @Override
    public void run() throws Exception {
        String json = Files.readString(Path.of(getScriptArgs()[0])).replaceAll("\\s+", " ");
        // The original entry point is 110d:071d; find where the loader put it.
        Address entry = currentProgram.getSymbolTable().getExternalEntryPointIterator().next();
        SegmentedAddress se = (SegmentedAddress) entry;
        segBase = se.getSegment() - 0x110d;
        println("segment base " + Integer.toHexString(segBase) + " entry " + entry);
        // DS is DGROUP (0x1b5a, loaded by the C start-up at 0d1d:015d) throughout the game's code.
        var ds = currentProgram.getRegister("DS");
        var ctx = currentProgram.getProgramContext();
        for (var blk : currentProgram.getMemory().getBlocks())
            if (blk.isInitialized())
                ctx.setValue(ds, blk.getStart(), blk.getEnd(), java.math.BigInteger.valueOf(0x1b5a + segBase));
        currentProgram.getSymbolTable().createLabel(addr(0x1b5a, 0), "DGROUP", SourceType.IMPORTED);
        Matcher m = Pattern.compile("\"at\": \"(\\w+):(\\w+)\", \"kind\": \"(\\w+)\", \"target\": \"(\\w+):(\\w+)\"(?:, \"overlay\": (\\d+))?").matcher(json);
        SymbolTable st = currentProgram.getSymbolTable();
        int n = 0;
        while (m.find()) {
            int ts = Integer.parseInt(m.group(1), 16), to = Integer.parseInt(m.group(2), 16);
            int gs = Integer.parseInt(m.group(4), 16), go = Integer.parseInt(m.group(5), 16);
            Address thunk = addr(ts, to);
            Address target = addr(gs, go);
            String name;
            if (m.group(6) != null)
                name = String.format("ovl%02d_%04x", Integer.parseInt(m.group(6)), go);
            else
                name = String.format("res_%04x_%04x", gs, go);
            st.createLabel(target, name, SourceType.IMPORTED);
            st.createLabel(thunk, "thunk_" + name, SourceType.IMPORTED);
            new DisassembleCommand(thunk, null, true).applyTo(currentProgram);
            new DisassembleCommand(target, null, true).applyTo(currentProgram);
            new CreateFunctionCmd(target).applyTo(currentProgram);
            n++;
        }
        // Overlay segments: name the memory blocks
        Matcher mo = Pattern.compile("\"index\": (\\d+), \"flags\": \\d+, \"file_ofs\": \\d+, \"size\": (\\d+), \"relocs\": \\d+, \"flat_seg\": \"(\\w+)\"").matcher(json);
        while (mo.find()) {
            int idx = Integer.parseInt(mo.group(1)), seg = Integer.parseInt(mo.group(3), 16);
            var blk = currentProgram.getMemory().getBlock(addr(seg, 0));
            if (blk != null && blk.getStart().equals(addr(seg, 0)))
                blk.setName(String.format("ovl%02d", idx));
            st.createLabel(addr(seg, 0), String.format("ovl%02d_start", idx), SourceType.IMPORTED);
        }
        println("seeded " + n + " thunks");
    }
}
