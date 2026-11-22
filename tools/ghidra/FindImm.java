import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.scalar.Scalar;

import java.util.HashSet;
import java.util.Set;

// Scans every instruction for a scalar operand equal to one of the given
// values and prints the containing function. Used to locate the 655/656-bone
// count checks.
public class FindImm extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            println("usage: FindImm <value-hex> [more values]");
            return;
        }
        Set<Long> wanted = new HashSet<>();
        for (String arg : args) {
            wanted.add(Long.decode(arg));
        }
        InstructionIterator instructions =
                currentProgram.getListing().getInstructions(true);
        int hits = 0;
        long scanned = 0;
        while (instructions.hasNext()) {
            Instruction instruction = instructions.next();
            scanned++;
            boolean matched = false;
            for (int op = 0; op < instruction.getNumOperands() && !matched; op++) {
                for (Object object : instruction.getOpObjects(op)) {
                    if (!(object instanceof Scalar)) {
                        continue;
                    }
                    long value = ((Scalar) object).getUnsignedValue();
                    if (!wanted.contains(value)) {
                        continue;
                    }
                    Function function = getFunctionContaining(instruction.getAddress());
                    println("HIT " + instruction.getAddress() + " imm=0x" +
                            Long.toHexString(value) + " fn=" +
                            (function == null ? "?"
                                    : function.getEntryPoint() + " " + function.getName()));
                    hits++;
                    matched = true;
                    break;
                }
            }
        }
        println("scanned=" + scanned + " hits=" + hits);
    }
}
