// The standalone native archive front (#389).
module;
#include <errno.h>
#include <sys/stat.h>
export module ycxx.driver.archive;

import std;
import ycxx.compile;
import ycxx.obj.archive;
import ycxx.pipeline;

namespace ycxx::driver {
namespace {

pipeline::Message archive_problem(std::string text, std::string code, std::string help = {}) {
  return {.offset = std::nullopt, .text = std::move(text), .where = "ycxx archive",
          .code = std::move(code), .help = std::move(help)};
}

std::string with_io_reason(std::string text, int reason) {
  if (reason != 0) text += ": " + std::generic_category().message(reason);
  return text;
}

std::expected<std::string, std::string> read_input(std::string_view name) {
  const auto cannot_read = [name](int reason) {
    return std::unexpected(with_io_reason(std::format("cannot read archive member '{}'", name), reason));
  };
  const auto too_large = [name] {
    return std::unexpected(std::format("{}: archive member size exceeds 10 decimal digits", name));
  };
  const std::filesystem::path path(name);
  std::error_code ec;
  const auto size = std::filesystem::file_size(path, ec);
  if (ec) return std::unexpected(std::format("cannot read archive member '{}': {}", name, ec.message()));
  if (size > obj::archive::max_member_size) return too_large();

  auto close = [](std::FILE* stream) { std::fclose(stream); };
  errno = 0;
  const std::unique_ptr<std::FILE, decltype(close)> file(std::fopen(path.c_str(), "rb"), close);
  if (!file) return cannot_read(errno);
  std::array<char, 64 * 1024> buffer;
  std::string bytes;
  for (;;) {
    errno = 0;
    const auto count = std::fread(buffer.data(), 1, buffer.size(), file.get());
    const int reason = errno;
    if (std::ferror(file.get())) return cannot_read(reason);
    if (count == 0) break;
    if (count > obj::archive::max_member_size - bytes.size()) return too_large();
    bytes.append(buffer.data(), count);
  }
  return bytes;
}

std::expected<std::filesystem::path, std::error_code> private_staging_directory(const std::filesystem::path& parent) try {
  std::random_device random;
  for (int attempt = 0; attempt < 16; ++attempt) {
    auto directory = parent / std::format(".ycxx-archive-{:08x}{:08x}", random(), random());
    if (::mkdir(directory.c_str(), 0700) == 0) return directory;
    const int reason = errno;
    if (reason != EEXIST) return std::unexpected(std::error_code(reason, std::generic_category()));
  }
  return std::unexpected(std::make_error_code(std::errc::file_exists));
} catch (const std::system_error& error) {
  return std::unexpected(error.code());
}

std::optional<pipeline::Message> replace_output(const std::filesystem::path& path, std::string_view bytes) {
  using std::filesystem::file_type;
  constexpr auto code = "archive.output";
  const auto& name = path.native();
  std::error_code ec;
  const auto type = std::filesystem::symlink_status(path, ec).type();
  if (type == file_type::directory)
    return archive_problem(std::format("cannot write archive '{}': it is a directory", name), code,
                           "pass an archive file path to '-o'");
  if (type != file_type::regular && type != file_type::symlink && type != file_type::not_found)
    return archive_problem(std::format("cannot write archive '{}': {}", name,
        ec ? ec.message() : "the destination must be a regular file or symbolic link"), code);
  if (!std::in_range<std::streamsize>(bytes.size()))
    return archive_problem(std::format("archive '{}' is too large to write", name), code);

  // Stage the new file beside its destination. A private directory lets the file use the
  // usual creation permissions while keeping simultaneous writers' temporary names distinct.
  const auto directory = private_staging_directory(path.parent_path());
  if (!directory) {
    auto diagnostic = archive_problem(std::format("cannot stage archive '{}': {}", name, directory.error().message()), code);
    if (directory.error() == std::errc::no_such_file_or_directory && !path.parent_path().empty())
      diagnostic.help = std::format("create the destination directory '{}' or choose another path with '-o'",
                                    path.parent_path().native());
    return diagnostic;
  }
  const auto peer = *directory / "archive";
  errno = 0;
  std::ofstream file(peer, std::ios::binary);
  int reason = errno;
  std::string_view operation = "open the staged file for archive";
  if (file) {
    operation = "write the staged file for archive";
    errno = 0;
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    reason = file ? 0 : errno;
    errno = 0;
    file.close();
    if (!file && reason == 0) reason = errno;
  }
  if (file) std::filesystem::rename(peer, path, ec);
  const auto replacement_error = ec;
  if (!file || replacement_error) std::filesystem::remove(peer, ec);
  std::filesystem::remove(*directory, ec);
  if (!file) return archive_problem(with_io_reason(std::format("cannot {} '{}'", operation, name), reason), code);
  if (replacement_error)
    return archive_problem(std::format("cannot replace archive '{}': {}", name, replacement_error.message()), code);
  return std::nullopt;
}

void archive_usage(std::ostream& out) {
  std::println(out, "usage: ycxx archive -o libfoo.a [--] [object ...]");
}

}  // namespace

export int run_archive(std::span<const std::string_view> args) {
  const auto fail = [](const pipeline::Message& message, int status) {
    std::string text;
    pipeline::render_diagnostic(text, message, "ycxx archive", true, false, compile::diagnostic_terminal());
    std::cerr << text;
    return status;
  };
  if (args.size() == 1 && args.front() == "--help") {
    archive_usage(std::cout);
    return 0;
  }
  if (args.size() < 2 || args[0] != "-o" || args[1].empty()) {
    const auto reason = args.empty() || args[0] != "-o" ? "expected '-o' followed by an archive file path"
                                                        : "'-o' requires a nonempty archive file path";
    fail(archive_problem(reason, "archive.invocation"), 2);
    archive_usage(std::cerr);
    return 2;
  }
  const auto output = args[1];
  args = args.subspan(2);
  if (!args.empty() && args.front() == "--") {
    args = args.subspan(1);
  } else {
    const auto option = std::ranges::find_if(args, [](std::string_view arg) { return arg.starts_with('-'); });
    if (option != args.end())
      return fail(archive_problem(std::format("unknown option '{}'", *option), "archive.invocation",
                                  "put '--' immediately after the archive path to accept object file names that begin with '-'"), 2);
  }

  std::vector<std::string> objects;
  std::vector<obj::archive::member_input> members;
  objects.reserve(args.size());
  members.reserve(args.size());
  for (const auto name : args) {
    auto bytes = read_input(name);
    if (!bytes) return fail(archive_problem(std::move(bytes.error()), "archive.input"), 1);
    members.push_back({name, objects.emplace_back(std::move(*bytes))});
  }
  auto archive = obj::archive::write(members);
  if (!archive) {
    auto diagnostic = archive_problem(std::move(archive.error()), "archive.member");
    diagnostic.notes.push_back({std::format("while creating archive '{}'", output)});
    return fail(diagnostic, 1);
  }
  if (const auto error = replace_output(std::filesystem::path(output), *archive)) return fail(*error, 1);
  return 0;
}

}  // namespace ycxx::driver
