// Give four-byte EE address words their native base on arm64 macOS.
//
// The game's binary records keep 32-bit EE addresses (types.h EE_PTR: Clang's
// __ptr32 __uptr, address space 271), and the decompiled code also carries
// addresses in 32-bit integers.  On Linux x86-64 the game image, its heap
// arena and its thread stacks lie below 4 GiB, so a zero-extended word is the
// native address.  The arm64 macOS kernel keeps the low 4 GiB of every process
// unmapped.  There the same objects lie in [4 GiB, 6 GiB) and an EE address
// word is the low half of the native address (platform/ee_address.h).
//
// This pass runs before Clang optimizes a game or engine translation unit:
//   - a compact pointer converted to a native one gets the 4 GiB base, as does
//     every load, store, call and memory intrinsic through a compact pointer;
//   - an integer converted to a native pointer gets the base when its value is
//     an EE address word (64 KiB up to 4 GiB).
// Null stays null and small integers kept in pointers stay as they are.  The
// other direction needs no change: truncation yields the word.
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/IntrinsicInst.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/Module.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/ErrorHandling.h>
#if __has_include(<llvm/Plugins/PassPlugin.h>)
#include <llvm/Plugins/PassPlugin.h>
#else
#include <llvm/Passes/PassPlugin.h>
#endif

using namespace llvm;

namespace {
constexpr unsigned CompactSpace = 271;      // __ptr32 __uptr
constexpr uint64_t Base = 1ull << 32;       // platform/ee_address.h kBase
constexpr uint64_t Lowest = 0x10000;        // platform/ee_address.h kLowestWord

bool compact(const Value *value)
{
    Type *type = value->getType();
    return type->isPointerTy() && type->getPointerAddressSpace() == CompactSpace;
}

bool nativePointer(Type *type)
{
    return type->isPointerTy() && type->getPointerAddressSpace() == 0;
}

// The native pointer of a compact one.
Value *widen(IRBuilderBase &ir, Value *word)
{
    Value *raw = ir.CreatePtrToInt(word, ir.getInt32Ty());
    Value *address = ir.CreateOr(ir.CreateZExt(raw, ir.getInt64Ty()), ir.getInt64(Base));
    return ir.CreateSelect(ir.CreateICmpEQ(raw, ir.getInt32(0)),
                           ConstantPointerNull::get(ir.getPtrTy()), ir.CreateIntToPtr(address, ir.getPtrTy()));
}

// The integer of a native pointer made from `value`.
Value *based(IRBuilderBase &ir, Value *value)
{
    Value *wide = ir.CreateZExtOrTrunc(value, ir.getInt64Ty());
    Value *word = ir.CreateICmpULT(ir.CreateSub(wide, ir.getInt64(Lowest)), ir.getInt64(Base - Lowest));
    return ir.CreateSelect(word, ir.CreateOr(wide, ir.getInt64(Base)), wide);
}

bool wideningCast(const Value *value)
{
    auto *expression = dyn_cast<ConstantExpr>(value);
    return expression && expression->getOpcode() == Instruction::AddrSpaceCast &&
           compact(expression->getOperand(0)) && nativePointer(expression->getType());
}

// Memory accesses through a compact pointer argument.
bool accessesMemory(Intrinsic::ID id)
{
    switch (id) {
    case Intrinsic::memcpy:
    case Intrinsic::memcpy_inline:
    case Intrinsic::memmove:
    case Intrinsic::memset:
    case Intrinsic::memset_inline:
    case Intrinsic::prefetch:
        return true;
    default:
        return false;
    }
}

class EeAddress : public PassInfoMixin<EeAddress> {
public:
    PreservedAnalyses run(Module &module, ModuleAnalysisManager &)
    {
        if (!Triple(module.getTargetTriple()).isAArch64())
            report_fatal_error("the EE address pass is for arm64 targets with a reserved low 4 GiB");
        for (GlobalVariable &global : module.globals())
            if (global.hasInitializer())
                checkInitializer(global, global.getInitializer());
        bool changed = false;
        for (Function &function : module) {
            SmallVector<Instruction *, 64> work;
            for (Instruction &inst : instructions(function))
                work.push_back(&inst);
            for (Instruction *inst : work)
                changed |= rewrite(module, *inst);
        }
        return changed ? PreservedAnalyses::none() : PreservedAnalyses::all();
    }

private:
    // No code runs for a static initializer: such a conversion needs ee_static_address.
    void checkInitializer(const GlobalVariable &global, const Constant *value)
    {
        if (wideningCast(value))
            report_fatal_error(Twine("static initializer of ") + global.getName() +
                               " converts a compact EE address to a native pointer");
        if (isa<ConstantExpr>(value) || isa<ConstantAggregate>(value))
            for (const Use &operand : value->operands())
                checkInitializer(global, cast<Constant>(operand.get()));
    }

    // Where the conversion for operand `index` of `inst` goes.
    Instruction *before(Instruction &inst, unsigned index)
    {
        if (auto *phi = dyn_cast<PHINode>(&inst))
            return phi->getIncomingBlock(index)->getTerminator();
        return &inst;
    }

    bool rewrite(Module &module, Instruction &inst)
    {
        bool changed = false;
        // Constant conversions folded into an operand.
        for (unsigned i = 0; i < inst.getNumOperands(); ++i)
            if (wideningCast(inst.getOperand(i))) {
                IRBuilder<> ir(before(inst, i));
                inst.setOperand(i, widen(ir, cast<ConstantExpr>(inst.getOperand(i))->getOperand(0)));
                changed = true;
            }
        auto through = [&](unsigned index) {
            if (!compact(inst.getOperand(index)))
                return;
            IRBuilder<> ir(&inst);
            inst.setOperand(index, widen(ir, inst.getOperand(index)));
            changed = true;
        };
        switch (inst.getOpcode()) {
        case Instruction::AddrSpaceCast:
            if (compact(inst.getOperand(0)) && nativePointer(inst.getType())) {
                IRBuilder<> ir(&inst);
                inst.replaceAllUsesWith(widen(ir, inst.getOperand(0)));
                inst.eraseFromParent();
                return true;
            }
            break;
        case Instruction::IntToPtr:
            if (nativePointer(inst.getType())) {
                IRBuilder<> ir(&inst);
                inst.setOperand(0, based(ir, inst.getOperand(0)));
                return true;
            }
            break;
        case Instruction::Load:
            through(LoadInst::getPointerOperandIndex());
            break;
        case Instruction::Store:
            through(StoreInst::getPointerOperandIndex());
            break;
        case Instruction::AtomicRMW:
            through(AtomicRMWInst::getPointerOperandIndex());
            break;
        case Instruction::AtomicCmpXchg:
            through(AtomicCmpXchgInst::getPointerOperandIndex());
            break;
        case Instruction::VAArg:
            through(0);
            break;
        case Instruction::Call:
        case Instruction::Invoke:
        case Instruction::CallBr:
            changed |= rewriteCall(module, cast<CallBase>(inst));
            break;
        }
        return changed;
    }

    bool rewriteCall(Module &module, CallBase &call)
    {
        Function *callee = call.getCalledFunction();
        if (callee && callee->isIntrinsic()) {
            if (!accessesMemory(callee->getIntrinsicID()))
                return false;
            bool changed = false;
            SmallVector<Type *, 8> parameters;
            for (Use &argument : call.args()) {
                if (compact(argument.get())) {
                    IRBuilder<> ir(&call);
                    argument.set(widen(ir, argument.get()));
                    changed = true;
                }
                parameters.push_back(argument->getType());
            }
            if (!changed)
                return false;
            // The declaration is overloaded on its pointer types.
            call.setCalledFunction(Intrinsic::getOrInsertDeclaration(&module, callee->getIntrinsicID(),
                                                                     call.getType(), parameters));
            return true;
        }
        if (!compact(call.getCalledOperand()))
            return false;
        IRBuilder<> ir(&call);
        call.setCalledOperand(widen(ir, call.getCalledOperand()));
        return true;
    }
};
} // namespace

extern "C" LLVM_ATTRIBUTE_WEAK PassPluginLibraryInfo llvmGetPassPluginInfo()
{
    return {LLVM_PLUGIN_API_VERSION, "GT3 EE address base", "1",
            [](PassBuilder &builder) {
                builder.registerPipelineStartEPCallback([](ModulePassManager &passes, OptimizationLevel) {
                    passes.addPass(EeAddress());
                });
            }};
}
