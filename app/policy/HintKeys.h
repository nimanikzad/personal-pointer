#pragma once

#include <QtTypes>

#include <optional>

namespace pp {

std::optional<int> hintDigit(quint32 scan);

class HintKeys {
public:
    static constexpr int pageSize = 100;
    void reset(int count = 0);
    bool page(int step);
    void back() { prefix_.reset(); }
    std::optional<int> digit(int digit);
    bool highlighted(int code) const { return !prefix_ || code / 10 == *prefix_; }
    std::optional<int> prefix() const { return prefix_; }
    int pageIndex() const { return page_; }
    int pageCount() const { return (count_ + pageSize - 1) / pageSize; }
    int visibleCount() const;
    int offset() const { return page_ * pageSize; }

private:
    int count_ = 0;
    int page_ = 0;
    std::optional<int> prefix_;
};

} // namespace pp
