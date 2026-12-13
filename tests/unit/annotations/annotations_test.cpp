// ycxx.annotations: TextSpan tracking, all 7 payload types, CodeOrigin lookup, and engine
// serialization round-trip (#3712).
import std;
import ycxx.annotations;
import ycxx.engine;
import ycxx.unit;

using namespace ycxx::annotations;
using ycxx::unit::check;

int main() {
  // SpanTracker computes both byte offsets and 1-based line/column.
  {
    std::string out;
    SpanTracker tr;
    out += "func {\n";
    TextSpan s1 = tr.mark_begin(out);
    out += "  %0 = add %1, %2\n";
    tr.mark_end(s1, out, out.size() - 1);
    check(s1.begin == 7, "s1 begin byte offset");
    check(s1.end == 24, "s1 end byte offset");
    check(s1.line == 2 && s1.column == 1, "s1 start line/col");
    check(s1.end_line == 2 && s1.end_column == 18, "s1 end line/col");
    check(std::string_view(out).substr(s1.begin, s1.end - s1.begin) == "  %0 = add %1, %2", "s1 text slice");

    TextSpan s2 = tr.mark_begin(out);
    out += "  ret %0\n";
    tr.mark_end(s2, out, out.size() - 1);
    check(s2.line == 3 && s2.column == 1, "s2 start line/col");
    check(s2.end_line == 3 && s2.end_column == 9, "s2 end line/col");
  }

  // CodeOrigin RLE push + binary search lookup.
  {
    std::vector<CodeOrigin> origins;
    push_code_origin(origins, 0, no_node);
    push_code_origin(origins, 4, no_node);  // deduplicated
    push_code_origin(origins, 8, 3);
    push_code_origin(origins, 12, 3);       // deduplicated
    push_code_origin(origins, 16, 7);
    check(origins.size() == 3, "RLE deduplicates adjacent identical origins");
    check(origin_at(origins, 0) == no_node, "offset 0 has no_node");
    check(origin_at(origins, 4) == no_node, "offset 4 has no_node");
    check(origin_at(origins, 8) == 3, "offset 8 maps to node 3");
    check(origin_at(origins, 12) == 3, "offset 12 maps to node 3");
    check(origin_at(origins, 16) == 7, "offset 16 maps to node 7");
    check(origin_at(origins, 24) == 7, "offset 24 maps to node 7");
  }

  // AnnotatedText with all 7 payload types + engine::serialize round-trip.
  {
    AnnotatedText doc;
    doc.text = "line1\nline2\n";
    const auto f0 = doc.intern_file("a.cpp");
    const auto f0_again = doc.intern_file("a.cpp");
    check(f0 == 0 && f0_again == 0, "file interning deduplicates");
    const auto empty_s = doc.intern_string("");
    check(empty_s == 0, "empty string is index 0");
    const auto s_dec = doc.intern_string("divrem");
    const auto s_rule = doc.intern_string("fuse_01");
    const auto s_ok = doc.intern_string("applied");
    const auto s_det = doc.intern_string("BL foo");
    const auto s_sz = doc.intern_string("size");
    const auto s_cat = doc.intern_string("legalize");
    const auto s_msg = doc.intern_string("split i128");

    const TextSpan sp{0, 5, 1, 1, 1, 6};
    doc.add(sp, SourceSpanAnnotation{f0, 10, 3, 10, 12});
    doc.add(sp, NodeRefAnnotation{CodeStage::asm_, NodeKind::inst, 0, 0, 4});
    doc.add(sp, OriginAnnotation{CodeStage::l2, 0, 5});
    doc.add(sp, TuningAnnotation{s_dec, s_rule, s_ok, 12, 1});
    doc.add(sp, CodegenAnnotation{CodegenFact::call_site, s_det, 16});
    doc.add(sp, MetricAnnotation{s_sz, 4, MetricUnit::bytes});
    doc.add(sp, NoteAnnotation{NoteSeverity::info, s_cat, s_msg});
    doc.sort();

    ycxx::engine::Sink sink;
    ycxx::engine::serialize(sink, doc);
    ycxx::engine::Source src(sink.bytes());
    const auto decoded = ycxx::engine::deserialize<AnnotatedText>(src);
    check(!src.failed() && src.done(), "engine deserialize succeeded");
    check(decoded == doc, "AnnotatedText round-trips identically");
  }

  return ycxx::unit::result("unit.annotations");
}
