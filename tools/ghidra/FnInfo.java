import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Instruction;

// Reports the function that contains an offset, the function before it, and a
// disassembly window around the offset. Useful when .pdata starts are missing.
public class FnInfo extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            println("usage: FnInfo <module-offset-hex> [more offsets]");
            return;
        }
        for (String arg : args) {
            long offset = Long.decode(arg);
            Address address = currentProgram.getImageBase().add(offset);
            Function containing = getFunctionContaining(address);
            println("### " + arg + " abs=" + address + " containing=" +
                    (containing == null ? "none"
                            : containing.getEntryPoint() + " " + containing.getName()));
            Function before = getFunctionBefore(address);
            if (before != null) {
                println("    prev=" + before.getEntryPoint() + " " + before.getName() +
                        " body=" + before.getBody().getMinAddress() +
                        ".." + before.getBody().getMaxAddress());
            }
            FunctionIterator next = currentProgram.getFunctionManager().getFunctions(address, true);
            int shown = 0;
            while (next.hasNext() && shown < 2) {
                Function f = next.next();
                println("    next=" + f.getEntryPoint() + " " + f.getName());
                shown++;
            }
            Address cursor = address.subtract(0x70);
            Address stop = address.add(0x30);
            int guard = 0;
            while (cursor.compareTo(stop) <= 0 && guard++ < 80) {
                Instruction instruction = getInstructionAt(cursor);
                if (instruction == null) {
                    println("    " + cursor + ": <no instruction>");
                    cursor = cursor.add(1);
                    continue;
                }
                println("    " + instruction.getAddress() + ": " + instruction);
                cursor = cursor.add(instruction.getLength());
            }
            println("");
        }
    }
}
