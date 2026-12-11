#include <iterator>
#include <optional>
#include <string_view>

class Tokenize {
public:
    explicit Tokenize(std::string_view str) : string_(str) {}

    std::optional<std::string_view> next() {
        return next(string_, begin_, end_);
    }

    class sentinel {};

    class iterator {
    public:
        using iterator_concept = std::input_iterator_tag;
        using iterator_category = std::input_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = std::string_view;

        iterator() = default;

        explicit iterator(const Tokenize &owner)
            : owner_(&owner),
              current_(Tokenize::next(owner.string_, begin_, end_)) {}

        std::string_view operator*() const { return *current_; }

        iterator &operator++() {
            current_ = Tokenize::next(owner_->string_, begin_, end_);
            return *this;
        }
        iterator operator++(int) {
            iterator tmp = *this;
            current_ = Tokenize::next(owner_->string_, begin_, end_);
            return tmp;
        }
        bool operator==(const iterator &other) const {
            return owner_ == other.owner_ && begin_ == other.begin_ &&
                   end_ == other.end_;
        }
        bool operator==(sentinel /*unused*/) const {
            return !current_.has_value();
        }

    private:
        const Tokenize *owner_{};
        std::size_t begin_{};
        std::size_t end_{};
        std::optional<std::string_view> current_;
    };

    [[nodiscard]] iterator begin() const { return iterator{*this}; }
    [[nodiscard]] sentinel end() const { return {}; }

private:
    std::string_view string_;
    std::size_t begin_{};
    std::size_t end_{};
    static constexpr std::string_view space = " \f\n\r\t\v";

    static std::optional<std::string_view>
    next(std::string_view string, std::size_t &begin, std::size_t &end) {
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
};
