#pragma once
// image_budget — how many of a thread's images go on one request.
//
// Every screenshot a session reads stays in its history, and every request
// re-sends all of them. Anthropic refuses a request over 32 MB or 100
// images, other providers far sooner, and the overflow path can only drop
// whole turns. So the oldest images are left out of the request (the
// transcript keeps them) with a note saying so; the newest, the ones the
// model is working from, always go.
//
// The cut moves in steps rather than one image at a time: a window sliding
// by one every turn would change the start of the request every turn and
// throw away the prompt cache each time. With keep=20, step=20 a request
// carries between 20 and 39 images by count, and the cut only moves when
// 20 more have arrived. A byte budget then moves it further in small steps
// for big images. OpenCode keeps a similar total-bytes budget.

#include <cstddef>
#include <functional>
#include <string_view>
#include <variant>
#include <vector>

#include "xibe/domain/conversation.hpp"

namespace xibe::image_budget {

inline constexpr std::size_t kKeep     = 20;
inline constexpr std::size_t kStep     = 20;
inline constexpr std::size_t kByteStep = 4;
// Raw bytes; base64 adds a third, which keeps the body under ~21 MB.
inline constexpr std::size_t kMaxBytes = 15u << 20;

inline constexpr std::string_view kUserNote =
    "\n[an image from this message was left out of the request to keep it small]";
inline constexpr std::string_view kToolNote =
    "\n[image left out of this request to keep it small; read the file again if you need it]";

struct Result {
    std::size_t dropped = 0;
    std::size_t kept    = 0;
    std::size_t bytes   = 0;   // raw bytes of the kept images
};

namespace detail {
// Every image list in the messages, oldest first, with the note to add when
// one of its images is dropped.
inline void each_list(std::vector<Message>& msgs,
                      const std::function<void(std::vector<ImageContent>&, std::string&,
                                               std::string_view)>& f) {
    for (auto& m : msgs) {
        if (m.role == Role::User && !m.images.empty()) f(m.images, m.text, kUserNote);
        for (auto& tc : m.tool_calls)
            if (auto* d = std::get_if<ToolUse::Done>(&tc.status); d && !d->images.empty())
                f(d->images, d->output, kToolNote);
    }
}
}  // namespace detail

[[nodiscard]] inline Result fit(std::vector<Message>& msgs, std::size_t keep = kKeep,
                                std::size_t step = kStep, std::size_t max_bytes = kMaxBytes) {
    std::vector<const ImageContent*> all;
    detail::each_list(msgs, [&](std::vector<ImageContent>& list, std::string&, std::string_view) {
        for (const auto& img : list) all.push_back(&img);
    });
    Result r;
    const std::size_t n = all.size();
    if (n == 0) return r;
    std::size_t cut = (keep > 0 && step > 0 && n >= keep + step) ? ((n - keep) / step) * step : 0;
    // Bytes of what would be sent, newest image always kept.
    auto bytes_from = [&](std::size_t from) {
        std::size_t b = 0;
        for (std::size_t i = from; i < n; ++i) b += all[i]->bytes().size();
        return b;
    };
    std::size_t bytes = bytes_from(cut);
    while (bytes > max_bytes && cut + 1 < n) {
        const std::size_t next = std::min(cut + kByteStep, n - 1);
        for (std::size_t i = cut; i < next; ++i) bytes -= all[i]->bytes().size();
        cut = next;
    }
    r.kept  = n - cut;
    r.bytes = bytes;
    if (cut == 0) return r;

    std::size_t idx = 0;
    detail::each_list(msgs, [&](std::vector<ImageContent>& list, std::string& text,
                                std::string_view note) {
        std::size_t drop = 0;
        while (drop < list.size() && idx + drop < cut) ++drop;
        idx += list.size();
        if (drop == 0) return;
        list.erase(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(drop));
        r.dropped += drop;
        text += note;
    });
    return r;
}

}  // namespace xibe::image_budget
