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
// This pass runs before Clang optimizes a translation unit of the port:
//   - a compact pointer converted to a native one gets the 4 GiB base, as does
//     every load, store, call and memory intrinsic through a compact pointer;
//   - a compact pointer among a call's variable arguments is passed as a
//     native one: C converts nothing there, and the callee takes a native
//     pointer from the list (printf's %s) or the word from its low half;
//   - an integer converted to a native pointer gets the base;
// both when the value is an EE address word, 64 KiB up to 4 GiB.  Null stays
// null and the small integers kept in pointers stay as they are.  The other
// direction needs no change: truncation yields the word.
//
// It also keeps one conversion as the EE and x86-64 do it.  A float cast to
// an integer type narrower than int is undefined in C outside the type's
// range.  egcs and x86-64 Clang convert to a signed 32-bit integer and cut
// it, so the value wraps ((u8)-2.0f is 254).  arm64 Clang converts an
// unsigned type with an instruction that gives 0 for every negative value,
// and leaves either kind's result uncut in its register, where the code after
// it takes the high bits for zeros or sign bits.  The pass writes the signed
// 32-bit conversion and the cut out.
//
// Built with GT3_EE_CHECKS (cmake -DGT3PC_EE_CHECKS=ON, a diagnostic build) the
// pass also calls the reporter of src/platform/macos/ee_checks.cpp where the
// program can go wrong without a fault: before an address is cut to a word or
// to a 32-bit integer, before a float becomes an integer, and before an
// integer division.  The reporter names each place once, when its value is
// one that an EE address word cannot hold or that x86-64 and arm64 convert
// differently.  With GT3_EE_LIST set in the compiler's environment it also
// lists, on stderr, each place an integer becomes a native pointer: the
// places where the base is added by the value alone.
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DebugInfoMetadata.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/IntrinsicInst.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/Module.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Support/ErrorHandling.h>
#include <llvm/Support/raw_ostream.h>
#include <cstdlib>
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

// The integer of a native pointer made from `value`: with the base when it
// is an EE address word.
Value *based(IRBuilderBase &ir, Value *value)
{
    Value *wide = ir.CreateZExtOrTrunc(value, ir.getInt64Ty());
    Value *word = ir.CreateICmpULT(ir.CreateSub(wide, ir.getInt64(Lowest)), ir.getInt64(Base - Lowest));
    return ir.CreateSelect(word, ir.CreateOr(wide, ir.getInt64(Base)), wide);
}

// The native pointer of a compact one, by the same rule: a field's null or
// small sentinel compares equal to the same constant made from an integer.
Value *widen(IRBuilderBase &ir, Value *word)
{
    return ir.CreateIntToPtr(based(ir, ir.CreatePtrToInt(word, ir.getInt32Ty())), ir.getPtrTy());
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

#ifdef GT3_EE_CHECKS
bool reporter(const Function &function)
{
    return function.getName().starts_with("gt3_ee_check");
}

void report(Module &module, Instruction &inst, const char *name, std::initializer_list<Value *> arguments)
{
    SmallVector<Type *, 2> types;
    for (Value *argument : arguments)
        types.push_back(argument->getType());
    FunctionCallee callee = module.getOrInsertFunction(
        name, FunctionType::get(Type::getVoidTy(module.getContext()), types, false));
    IRBuilder<> ir(&inst);
    ir.CreateCall(callee, ArrayRef<Value *>(arguments.begin(), arguments.size()));
}

// The diagnostic calls, placed before the instruction they describe.
void probe(Module &module, Instruction &inst)
{
    IRBuilder<> ir(&inst);
    Type *type = inst.getType();
    switch (inst.getOpcode()) {
    case Instruction::AddrSpaceCast:
        if (compact(&inst) && nativePointer(inst.getOperand(0)->getType()))
            report(module, inst, "gt3_ee_check_word", {inst.getOperand(0)});
        break;
    case Instruction::PtrToInt:
        if (nativePointer(inst.getOperand(0)->getType()) && type->isIntegerTy() && type->getIntegerBitWidth() <= 32)
            report(module, inst, "gt3_ee_check_integer", {inst.getOperand(0)});
        break;
    case Instruction::IntToPtr:
        if (nativePointer(type) && getenv("GT3_EE_LIST")) {
            // (the line's own file: an inlined header's, not the translation unit's)
            const DebugLoc &where = inst.getDebugLoc();
            errs() << "ee list: integer to pointer at ";
            if (where)
                errs() << where->getDirectory() << '/' << where->getFilename() << ':' << where.getLine();
            else
                errs() << module.getSourceFileName() << ":0";
            errs() << " in " << inst.getFunction()->getName() << '\n';
        }
        break;
    case Instruction::FPToUI:
    case Instruction::FPToSI:
        if (type->isIntegerTy() && inst.getOperand(0)->getType()->isFloatingPointTy()) {
            Value *value = ir.CreateFPCast(inst.getOperand(0), ir.getDoubleTy());
            report(module, inst, inst.getOpcode() == Instruction::FPToUI ? "gt3_ee_check_unsigned" : "gt3_ee_check_signed",
                   {value, ir.getInt32(type->getIntegerBitWidth())});
        }
        break;
    case Instruction::SDiv:
    case Instruction::UDiv:
    case Instruction::SRem:
    case Instruction::URem:
        if (type->isIntegerTy() && type->getIntegerBitWidth() <= 64 && !isa<Constant>(inst.getOperand(1)))
            report(module, inst, "gt3_ee_check_divisor", {ir.CreateZExt(inst.getOperand(1), ir.getInt64Ty())});
        break;
    }
}
#endif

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
#ifdef GT3_EE_CHECKS
            if (!reporter(function))
                for (Instruction *inst : work) {
                    probe(module, *inst);
                    changed = true;
                }
#endif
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
        case Instruction::FPToUI:
        case Instruction::FPToSI:
            // (the signed 32-bit conversion, cut: the EE's and x86-64's result)
            if (inst.getType()->isIntegerTy() && inst.getType()->getIntegerBitWidth() < 32) {
                IRBuilder<> ir(&inst);
                inst.replaceAllUsesWith(ir.CreateTrunc(ir.CreateFPToSI(inst.getOperand(0), ir.getInt32Ty()), inst.getType()));
                inst.eraseFromParent();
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
        bool changed = false;
        // The variable arguments: no parameter type converts them.
        FunctionType *type = call.getFunctionType();
        if (type->isVarArg())
            for (unsigned i = type->getNumParams(); i < call.arg_size(); ++i)
                if (compact(call.getArgOperand(i))) {
                    IRBuilder<> ir(&call);
                    call.setArgOperand(i, widen(ir, call.getArgOperand(i)));
                    changed = true;
                }
        if (!compact(call.getCalledOperand()))
            return changed;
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
