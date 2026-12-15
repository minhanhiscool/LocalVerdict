#pragma once

#include <iterator>
#include <optional>
#include <string_view>

class Tokenize {
public:
    explicit Tokenize(std::string_view str);
    std::optional<std::string_view> next();

    class sentinel {};
    class iterator {
    public:
        using iterator_concept = std::input_iterator_tag;
        using iterator_category = std::input_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = std::string_view;

        iterator() = default;

        explicit iterator(const Tokenize &owner);

        std::string_view operator*() const;

        iterator &operator++();
        iterator operator++(int);
        bool operator==(const iterator &other) const;
        bool operator==(sentinel /*unused*/) const;

    private:
        const Tokenize *owner_{};
        std::size_t begin_{};
        std::size_t end_{};
        std::optional<std::string_view> current_;
    };

    [[nodiscard]] iterator begin() const;
    [[nodiscard]] sentinel end() const;

private:
    std::string_view string_;
    std::size_t begin_{};
    std::size_t end_{};
    static constexpr std::string_view space = " \f\n\r\t\v";

    static std::optional<std::string_view>
    next(std::string_view string, std::size_t &begin, std::size_t &end);
};
