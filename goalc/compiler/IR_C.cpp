/*!
 * @file IR_C.cpp
 * C source generation for each IR. The semantics match the x86-64 backend in IR.cpp, and the
 * helpers used by the generated code are in game/kernel/common/goal_aot.h
 */

#include <cstring>

#include "CEmitter.h"
#include "IR.h"

#include "fmt/format.h"

namespace {
[[noreturn]] void asm_only(const char* name) {
  // these depend on how the native stack is laid out.
  throw std::runtime_error(
      fmt::format("{} can only be used in an asm-func when generating C code", name));
}

bool is_vec(const RegVal* rv) {
  const auto c = rv->ireg().reg_class;
  return c == RegClass::INT_128 || c == RegClass::VECTOR_FLOAT;
}
}  // namespace

void IR_Return::do_codegen_c(CEmitter& c) const {
  c.move(m_return_reg, m_value);
}

void IR_LoadConstant64::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("0x{:x}ull", m_value));
}

void IR_LoadSymbolPointer::do_codegen_c(CEmitter& c) const {
  const auto val = fmt::format("(u64){}", c.symbol(m_name));
  if (is_vec(m_dest)) {
    c.write(m_dest, fmt::format("g2v({})", val));
  } else {
    c.write(m_dest, val);
  }
}

void IR_SetSymbolValue::do_codegen_c(CEmitter& c) const {
  c.line(fmt::format("ST32({}, 0, {});", c.symbol(m_dest->name()), c.read(m_src)));
}

void IR_GetSymbolValue::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("{}({}, 0)", m_sext ? "LDS32" : "LDU32", c.symbol(m_src->name())));
}

void IR_RegSet::do_codegen_c(CEmitter& c) const {
  c.move(m_dest, m_src);
}

void IR_FunctionCall::do_codegen_c(CEmitter& c) const {
  std::string types, args;
  for (auto* arg : m_args) {
    if (!types.empty()) {
      types += ", ";
      args += ", ";
    }
    types += is_vec(arg) ? "v128" : "u64";
    args += c.read(arg);
  }
  if (types.empty()) {
    types = "void";
  }
  c.write(m_ret, fmt::format("(({} (*)({}))GOAL_FUNC({}))({})", is_vec(m_ret) ? "v128" : "u64",
                             types, c.read(m_func), args));
}

void IR_RegValAddr::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("goal_stack_addr(&{})", c.read(m_src)));
}

void IR_StaticVarAddr::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("(u64){}", c.static_addr(m_src->rec, m_src->get_addr_offset())));
}

void IR_StaticVarLoad::do_codegen_c(CEmitter& c) const {
  if (auto* as_float = dynamic_cast<const StaticFloat*>(m_src)) {
    u32 bits;
    memcpy(&bits, &as_float->value, sizeof(bits));
    c.write(m_dest, fmt::format("g2f(0x{:x})", bits));
    return;
  }
  c.write(m_dest, fmt::format("{}({}, 0)", is_vec(m_dest) ? "LDV" : "LDF",
                              c.static_addr(m_src->rec, 0)));
}

void IR_FunctionAddr::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("(u64){}", c.function_addr(m_src)));
}

void IR_IntegerMath::do_codegen_c(CEmitter& c) const {
  const auto d = c.read(m_dest);
  auto binary = [&](const char* op) {
    c.write(m_dest, fmt::format("{} {} {}", d, op, c.read(m_arg)));
  };
  auto func = [&](const char* name) {
    c.write(m_dest, fmt::format("{}({}, {})", name, d, c.read(m_arg)));
  };
  switch (m_kind) {
    case IntegerMathKind::ADD_64:
      return binary("+");
    case IntegerMathKind::SUB_64:
      return binary("-");
    case IntegerMathKind::AND_64:
      return binary("&");
    case IntegerMathKind::OR_64:
      return binary("|");
    case IntegerMathKind::XOR_64:
      return binary("^");
    case IntegerMathKind::IMUL_64:
      return binary("*");
    case IntegerMathKind::NOT_64:
      return c.write(m_dest, "~" + d);
    case IntegerMathKind::SHLV_64:
      return func("SHLV");
    case IntegerMathKind::SHRV_64:
      return func("SHRV");
    case IntegerMathKind::SARV_64:
      return func("SARV");
    case IntegerMathKind::SHL_64:
      return c.write(m_dest, fmt::format("{} << {}", d, m_shift_amount & 63));
    case IntegerMathKind::SHR_64:
      return c.write(m_dest, fmt::format("{} >> {}", d, m_shift_amount & 63));
    case IntegerMathKind::SAR_64:
      return c.write(m_dest, fmt::format("(u64)((s64){} >> {})", d, m_shift_amount & 63));
    case IntegerMathKind::IMUL_32:
      return func("IMUL32");
    case IntegerMathKind::IDIV_32:
      return func("IDIV32");
    case IntegerMathKind::UDIV_32:
      return func("UDIV32");
    case IntegerMathKind::IMOD_32:
      return func("IMOD32");
    case IntegerMathKind::UMOD_32:
      return func("UMOD32");
  }
  throw std::runtime_error("CEmitter: unknown IntegerMathKind");
}

void IR_FloatMath::do_codegen_c(CEmitter& c) const {
  const auto d = c.read(m_dest);
  const auto a = c.read(m_arg);
  switch (m_kind) {
    case FloatMathKind::DIV_SS:
      return c.write(m_dest, fmt::format("{} / {}", d, a));
    case FloatMathKind::MUL_SS:
      return c.write(m_dest, fmt::format("{} * {}", d, a));
    case FloatMathKind::ADD_SS:
      return c.write(m_dest, fmt::format("{} + {}", d, a));
    case FloatMathKind::SUB_SS:
      return c.write(m_dest, fmt::format("{} - {}", d, a));
    case FloatMathKind::MIN_SS:
      return c.write(m_dest, fmt::format("({0} < {1} ? {0} : {1})", d, a));
    case FloatMathKind::MAX_SS:
      return c.write(m_dest, fmt::format("({0} > {1} ? {0} : {1})", d, a));
    case FloatMathKind::SQRT_SS:
      return c.write(m_dest, fmt::format("__builtin_sqrtf({})", a));
  }
  throw std::runtime_error("CEmitter: unknown FloatMathKind");
}

void IR_GotoLabel::do_codegen_c(CEmitter& c) const {
  c.line(fmt::format("goto {};", c.label(m_dest->idx)));
}

void IR_ConditionalBranch::do_codegen_c(CEmitter& c) const {
  const auto a = c.read(condition.a);
  const auto b = c.read(condition.b);
  std::string test;
  if (condition.is_float) {
    // match what the x86 comparison and jumps do with NaNs.
    switch (condition.kind) {
      case ConditionKind::EQUAL:
        test = fmt::format("!({0} < {1} || {0} > {1})", a, b);
        break;
      case ConditionKind::NOT_EQUAL:
        test = fmt::format("{0} < {1} || {0} > {1}", a, b);
        break;
      case ConditionKind::LEQ:
        test = fmt::format("!({} > {})", a, b);
        break;
      case ConditionKind::LT:
        test = fmt::format("!({} >= {})", a, b);
        break;
      case ConditionKind::GEQ:
        test = fmt::format("{} >= {}", a, b);
        break;
      case ConditionKind::GT:
        test = fmt::format("{} > {}", a, b);
        break;
      default:
        throw std::runtime_error("CEmitter: unknown condition");
    }
  } else {
    const char* op = nullptr;
    switch (condition.kind) {
      case ConditionKind::EQUAL:
        op = "==";
        break;
      case ConditionKind::NOT_EQUAL:
        op = "!=";
        break;
      case ConditionKind::LEQ:
        op = "<=";
        break;
      case ConditionKind::LT:
        op = "<";
        break;
      case ConditionKind::GEQ:
        op = ">=";
        break;
      case ConditionKind::GT:
        op = ">";
        break;
      default:
        throw std::runtime_error("CEmitter: unknown condition");
    }
    const char* cast = condition.is_signed ? "(s64)" : "";
    test = fmt::format("{0}{1} {2} {0}{3}", cast, a, op, b);
  }
  c.line(fmt::format("if ({}) goto {};", test, c.label(label.idx)));
}

void IR_Null::do_codegen_c(CEmitter&) const {}

void IR_ValueReset::do_codegen_c(CEmitter&) const {}

void IR_FloatToInt::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("F2I({})", c.read(m_src)));
}

void IR_IntToFloat::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("(float)(s32){}", c.read(m_src)));
}

void IR_GetStackAddr::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("goal_stack_addr(&stk[{}])", m_slot));
}

void IR_Nop::do_codegen_c(CEmitter&) const {}

void IR_LoadConstOffset::do_codegen_c(CEmitter& c) const {
  const auto base = c.read(m_base);
  if (m_dest->ireg().reg_class == RegClass::GPR_64) {
    c.write(m_dest, fmt::format("LD{}{}({}, {})", m_info.sign_extend ? "S" : "U", m_info.size * 8,
                                base, m_offset));
  } else if (m_dest->ireg().reg_class == RegClass::FLOAT && m_info.size == 4) {
    c.write(m_dest, fmt::format("LDF({}, {})", base, m_offset));
  } else if (is_vec(m_dest) && m_info.size == 16) {
    c.write(m_dest, fmt::format("LDV({}, {})", base, m_offset));
  } else {
    throw std::runtime_error("IR_LoadConstOffset::do_codegen_c not supported");
  }
}

void IR_StoreConstOffset::do_codegen_c(CEmitter& c) const {
  const auto base = c.read(m_base);
  const auto val = c.read(m_value);
  if (m_value->ireg().reg_class == RegClass::GPR_64) {
    c.line(fmt::format("ST{}({}, {}, {});", m_size * 8, base, m_offset, val));
  } else if (m_value->ireg().reg_class == RegClass::FLOAT && m_size == 4) {
    c.line(fmt::format("STF({}, {}, {});", base, m_offset, val));
  } else if (is_vec(m_value) && m_size == 16) {
    c.line(fmt::format("STV({}, {}, {});", base, m_offset, val));
  } else {
    throw std::runtime_error("IR_StoreConstOffset::do_codegen_c not supported");
  }
}

void IR_AsmRet::do_codegen_c(CEmitter&) const {
  asm_only(".ret");
}

void IR_AsmPush::do_codegen_c(CEmitter&) const {
  asm_only(".push");
}

void IR_AsmPop::do_codegen_c(CEmitter&) const {
  asm_only(".pop");
}

void IR_JumpReg::do_codegen_c(CEmitter&) const {
  asm_only(".jr");
}

void IR_AsmSub::do_codegen_c(CEmitter& c) const {
  c.write(m_dst, fmt::format("{} - {}", c.read(m_dst), c.read(m_src)));
}

void IR_AsmAdd::do_codegen_c(CEmitter& c) const {
  c.write(m_dst, fmt::format("{} + {}", c.read(m_dst), c.read(m_src)));
}

void IR_AsmBreak::do_codegen_c(CEmitter& c) const {
  c.line("goal_break();");
}

void IR_AsmFNop::do_codegen_c(CEmitter&) const {}

void IR_AsmFWait::do_codegen_c(CEmitter&) const {}

void IR_GetSymbolValueAsm::do_codegen_c(CEmitter& c) const {
  c.write(m_dest, fmt::format("{}({}, 0)", m_sext ? "LDS32" : "LDU32", c.symbol(m_sym_name)));
}

void IR_RegSetAsm::do_codegen_c(CEmitter& c) const {
  c.move(m_dst, m_src);
}

void IR_VFMath3Asm::do_codegen_c(CEmitter& c) const {
  const char* f = nullptr;
  switch (m_kind) {
    case Kind::XOR:
      f = "V_XOR";
      break;
    case Kind::SUB:
      f = "V_SUBF";
      break;
    case Kind::ADD:
      f = "V_ADDF";
      break;
    case Kind::MUL:
      f = "V_MULF";
      break;
    case Kind::MAX:
      f = "V_MAXF";
      break;
    case Kind::MIN:
      f = "V_MINF";
      break;
    case Kind::DIV:
      f = "V_DIVF";
      break;
  }
  c.write(m_dst, fmt::format("{}({}, {})", f, c.read(m_src1), c.read(m_src2)));
}

void IR_Int128Math3Asm::do_codegen_c(CEmitter& c) const {
  // these are named after the MIPS instructions, with the arguments in the MIPS order.
  const char* f = nullptr;
  switch (m_kind) {
    case Kind::PEXTUB:
      f = "PEXTUB";
      break;
    case Kind::PEXTUH:
      f = "PEXTUH";
      break;
    case Kind::PEXTUW:
      f = "PEXTUW";
      break;
    case Kind::PEXTLB:
      f = "PEXTLB";
      break;
    case Kind::PEXTLH:
      f = "PEXTLH";
      break;
    case Kind::PEXTLW:
      f = "PEXTLW";
      break;
    case Kind::PCPYUD:
      f = "PCPYUD";
      break;
    case Kind::PCPYLD:
      f = "PCPYLD";
      break;
    case Kind::PSUBW:
      f = "PSUBW";
      break;
    case Kind::PCEQB:
      f = "PCEQB";
      break;
    case Kind::PCEQH:
      f = "PCEQH";
      break;
    case Kind::PCEQW:
      f = "PCEQW";
      break;
    case Kind::PCGTB:
      f = "PCGTB";
      break;
    case Kind::PCGTH:
      f = "PCGTH";
      break;
    case Kind::PCGTW:
      f = "PCGTW";
      break;
    case Kind::POR:
      f = "V_OR";
      break;
    case Kind::PXOR:
      f = "V_XOR";
      break;
    case Kind::PAND:
      f = "V_AND";
      break;
    case Kind::PACKUSWB:
      f = "PACKUSWB";
      break;
    case Kind::PADDB:
      f = "PADDB";
      break;
  }
  c.write(m_dst, fmt::format("{}({}, {})", f, c.read(m_src1), c.read(m_src2)));
}

void IR_Int128Math2Asm::do_codegen_c(CEmitter& c) const {
  const char* f = nullptr;
  switch (m_kind) {
    case Kind::PW_SLL:
      f = "PW_SLL";
      break;
    case Kind::PW_SRL:
      f = "PW_SRL";
      break;
    case Kind::PW_SRA:
      f = "PW_SRA";
      break;
    case Kind::PH_SLL:
      f = "PH_SLL";
      break;
    case Kind::PH_SRL:
      f = "PH_SRL";
      break;
    case Kind::VPSRLDQ:
      f = "VPSRLDQ";
      break;
    case Kind::VPSLLDQ:
      f = "VPSLLDQ";
      break;
    case Kind::VPSHUFLW:
      f = "VPSHUFLW";
      break;
    case Kind::VPSHUFHW:
      f = "VPSHUFHW";
      break;
  }
  ASSERT(m_imm.has_value() && *m_imm >= 0 && *m_imm <= 255);
  c.write(m_dst, fmt::format("{}({}, {})", f, c.read(m_src), *m_imm));
}

void IR_VFMath2Asm::do_codegen_c(CEmitter& c) const {
  c.write(m_dst, fmt::format("{}({})", m_kind == Kind::ITOF ? "V_ITOF" : "V_FTOI", c.read(m_src)));
}

void IR_BlendVF::do_codegen_c(CEmitter& c) const {
  c.write(m_dst, fmt::format("V_BLEND({}, {}, {})", c.read(m_src1), c.read(m_src2), m_mask & 0xf));
}

void IR_SplatVF::do_codegen_c(CEmitter& c) const {
  c.write(m_dst, fmt::format("V_SPLAT({}, {})", c.read(m_src), fmt::underlying(m_element)));
}

void IR_SwizzleVF::do_codegen_c(CEmitter& c) const {
  c.write(m_dst, fmt::format("V_SWIZZLE({}, {})", c.read(m_src), m_controlBytes));
}

void IR_SqrtVF::do_codegen_c(CEmitter& c) const {
  c.write(m_dst, fmt::format("V_SQRTF({})", c.read(m_src)));
}
