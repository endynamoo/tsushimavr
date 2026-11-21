import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;

public class DumpCallers extends GhidraScript {
    private DecompInterface decompiler;

    private void dumpFunction(Function function) {
        if (function == null) {
            return;
        }
        println("=== " + function.getEntryPoint() + " : " + function.getName() + " ===");
        DecompileResults results = decompiler.decompileFunction(function, 180, monitor);
        if (!results.decompileCompleted()) {
            println("decompile failed: " + results.getErrorMessage());
            return;
        }
        println(results.getDecompiledFunction().getC());
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            println("usage: DumpCallers <module-offset-hex> [more offsets]");
            return;
        }
        decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        for (String arg : args) {
            long offset = Long.decode(arg);
            Address address = currentProgram.getImageBase().add(offset);
            Function function = getFunctionContaining(address);
            if (function == null) {
                println("=== " + arg + " @ " + address + " : no containing function ===");
                continue;
            }
            println("*** target " + arg + " is inside " + function.getEntryPoint() + " " +
                    function.getName());
            dumpFunction(function);
            ReferenceIterator references = currentProgram.getReferenceManager()
                    .getReferencesTo(function.getEntryPoint());
            int count = 0;
            for (Reference reference : references) {
                Function caller = getFunctionContaining(reference.getFromAddress());
                if (caller != null && !caller.equals(function)) {
                    dumpFunction(caller);
                    if (++count >= 8) {
                        break;
                    }
                }
            }
        }
        decompiler.dispose();
    }
}
