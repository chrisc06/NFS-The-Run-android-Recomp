"""Specialize the two straight-line vector transforms in the supported guest."""
import re

OPS = {"vaddsws": "Add", "vsubsws": "Subtract", "vctsxs": "Convert",
       "vcfpsxws128": "Convert", "vsraw": "Shift", "vsraw128": "Shift",
       "vperm": "Permute", "vperm128": "Permute"}


def vector_block(block):
    if re.search(r"^loc_|^\t// b|\bgoto\b|\breturn\b", block, re.M):
        raise ValueError("Unexpected branch inside block transform")
    result = ["\t{\n\t\tnfs::BlockVectors vectors;\n"]
    for part in re.split(r"(?=^\t// )", block, flags=re.M):
        if not part:
            continue
        inst = part.splitlines()[0].strip().removeprefix("// ")
        op, _, operands = inst.partition(" ")
        if op not in OPS:
            result.append(part)
            continue
        args = operands.split(",")
        if OPS[op] == "Convert" and args.pop() != "0":
            raise ValueError("Unexpected scaled conversion")
        if not all(re.fullmatch(r"v\d+", arg) for arg in args):
            raise ValueError(f"Unexpected operands for {op}")
        refs = ", ".join("ctx." + arg for arg in args)
        result.append(f"\t\tvectors.{OPS[op]}({refs});\n")
    result.append("\t\tctx.vscr.sat |= u8(vectors.Saturated());\n\t}\n")
    return "".join(result)


def specialize(source):
    guard = "#if defined(__ANDROID__) && defined(__aarch64__)\n"
    start = source.index("DEFINE_REX_FUNC(sub_83198108) {")
    for before, after in (("goto loc_831997D8;\n", "\t// b 0x8319a5d8\n"),
                          ("loc_831997D8:\n", "loc_8319A5D8:\n")):
        begin = source.index(before, start) + len(before)
        end = source.index(after, begin)
        block = source[begin:end]
        source = (source[:begin] + guard + vector_block(block) +
                  "#else\n" + block + "#endif\n" + source[end:])
    return guard + '#include "src/block_vectors.h"\n#endif\n' + source
