#include "tokenize.h"
#include <optional>
#include <string_view>

Tokenize::Tokenize(std::string_view str) : string_(str) {}
std::optional<std::string_view> Tokenize::next() {
    return next(string_, begin_, end_);
}
Tokenize::iterator::iterator(const Tokenize &owner)
    : owner_(&owner), current_(Tokenize::next(owner.string_, begin_, end_)) {}

std::string_view Tokenize::iterator::operator*() const { return *current_; }

Tokenize::iterator &Tokenize::iterator::operator++() {
    current_ = Tokenize::next(owner_->string_, begin_, end_);
    return *this;
}
Tokenize::iterator Tokenize::iterator::operator++(int) {
    iterator tmp = *this;
    current_ = Tokenize::next(owner_->string_, begin_, end_);
    return tmp;
}
bool Tokenize::iterator::operator==(const iterator &other) const {
    return owner_ == other.owner_ && begin_ == other.begin_ &&
           end_ == other.end_;
}
bool Tokenize::iterator::operator==(sentinel /*unused*/) const {
    return !current_.has_value();
}

Tokenize::iterator Tokenize::begin() const { return iterator{*this}; }
Tokenize::sentinel Tokenize::end() const { return {}; }

std::optional<std::string_view>
Tokenize::next(std::string_view string, std::size_t &begin, std::size_t &end) {
    begin = string.find_first_not_of(space, end);
    if (begin == std::string_view::npos) {
        return std::nullopt;
    }
    end = string.find_first_of(space, begin);

    if (end == std::string_view::npos) {
        end = string.size();
    }

    auto token = string.substr(begin, end - begin);

    return token;
}
