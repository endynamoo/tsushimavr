import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

public class DumpAt extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            println("usage: DumpAt <module-offset-hex> [more offsets]");
            return;
        }
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        for (String arg : args) {
            long offset = Long.decode(arg);
            Address address = currentProgram.getImageBase().add(offset);
            Function function = getFunctionContaining(address);
            if (function == null) {
                disassemble(address);
                function = createFunction(address, "target_" + Long.toHexString(offset));
            }
            if (function == null) {
                println("=== " + arg + " @ " + address + " : no function ===");
                continue;
            }
            println("=== " + arg + " @ " + address + " : " + function.getName() + " ===");
            DecompileResults results = decompiler.decompileFunction(function, 120, monitor);
            if (!results.decompileCompleted()) {
                println("decompile failed: " + results.getErrorMessage());
                continue;
            }
            println(results.getDecompiledFunction().getC());
        }
        decompiler.dispose();
    }
}
