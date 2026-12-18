#include <string>
#include <stdexcept>
#include <iostream>
#include <vector>
#include <charconv>
#include <iterator>
#include <algorithm>
#include <optional>


class Range {
    friend class Ranges;
private:
    size_t _first = 0;
    size_t _last = 0;
    bool _valid = false;

public:
    explicit Range(const std::string& range_str) {
        if (range_str.empty()) return;

        // Find the dash position
        size_t dash_pos = range_str.find('-');

        if (dash_pos == 0) return;
        if (dash_pos == range_str.size() - 1) return;

        const bool no_dash = dash_pos == std::string::npos;

        // Parse start
        const char* const first_end = range_str.c_str() + (no_dash ? range_str.size() : dash_pos);
        const auto result1 = std::from_chars(range_str.c_str(), first_end, _first);
        if (result1.ec != std::errc() || result1.ptr != first_end) return;

        // Parse end
        if (no_dash) _last = _first;
        else {
            const char* const range_end = range_str.c_str() + range_str.size();
            const auto result2 = std::from_chars(range_str.c_str() + dash_pos + 1, range_end, _last);
            if (result2.ec != std::errc() || result2.ptr != range_end) return;
        }

        _valid = _first <= _last;
    }

    explicit Range(const size_t start, const size_t end) : _first(start), _last(end) {
        _valid = !(_first > _last);
    }

    explicit Range(const size_t start) : _first(start), _last(start), _valid(true) {}

    bool empty() const noexcept { return !_valid; }
    bool valid() const noexcept { return _valid; }

    size_t size() const noexcept { return _valid ? _last - _first + 1 : 0; }
    size_t first() const noexcept  { return _valid ? _first : 0; }
    size_t last() const noexcept  { return _valid ? _last : 0; }

    struct iterator {
        // Required by std::iterator_traits (std::reverse_iterator, etc.).
        using iterator_category = std::forward_iterator_tag;
        using value_type        = size_t;
        using difference_type   = std::ptrdiff_t;
        using pointer           = const size_t*;
        using reference         = size_t;

        size_t current;
        
        size_t operator*() const noexcept { return current; }
        
        iterator& operator++() noexcept {
            ++current;
            return *this;
        }
        
        iterator operator++(int) noexcept {
            iterator tmp = *this;
            ++current;
            return tmp;
        }
        
        bool operator==(const iterator& other) const noexcept {
            return current == other.current;
        }
        
        bool operator!=(const iterator& other) const noexcept {
            return !(*this == other);
        }
    };
    
    iterator begin() const noexcept { 
        return _valid ? iterator{_first} : iterator{0}; 
    }
    
    iterator end() const noexcept { 
        return _valid ? iterator{_last + 1} : iterator{0}; 
    }
    
    // 反向迭代支持
    auto rbegin() const {
        return std::make_reverse_iterator(end());
    }
    
    auto rend() const {
        return std::make_reverse_iterator(begin());
    }

    std::string to_string() const {
        if (!_valid) return "";
        if (_first == _last) return std::to_string(_first);
        return std::to_string(_first) + "-" + std::to_string(_last);
    }
    
    bool contains(size_t value) const {
        return _valid && value >= _first && value <= _last;
    }

    static bool overlaps(const Range& a, const Range& b) {
        if (!a.valid() || !b.valid()) return false;
        return a._first <= b._last && b._first <= a._last;
    }
    
    bool overlaps_with(const Range& other) const {
        return overlaps(*this, other);
    }

    static bool adjacent(const Range& a, const Range& b) {
        if (!a.valid() || !b.valid()) return false;
        return (a._last + 1 == b._first) || (b._last + 1 == a._first);
    }

    bool adjacent_with(const Range& other) const {
        return adjacent(*this, other);
    }

    static bool mergeable(const Range& a, const Range& b) {
        return a.overlaps_with(b) || a.adjacent_with(b);
    }

    static std::optional<Range> merge(const Range& a, const Range& b) {
        if (!mergeable(a, b)) return std::nullopt;
        
        size_t first = (std::min)(a._first, b._first);
        size_t last = (std::max)(a._last, b._last);
        
        return Range(first, last);
    }

    std::optional<Range> merge(const Range& other) const {
        return merge(*this, other);
    }

    std::vector<Range> subtract(const Range& other) const {
        std::vector<Range> result;
        if (!_valid) return result;
        if (!other.valid() || !overlaps_with(other)) {
            result.push_back(*this);
            return result;
        }
        
        if (_first < other._first) {
            result.emplace_back(_first, other._first - 1);
        }
        if (_last > other._last) {
            result.emplace_back(other._last + 1, _last);
        }
        return result;
    }

    static std::optional<Range> intersect(const Range& a, const Range& b) {
        if (!a.overlaps_with(b)) return std::nullopt;
        
        const size_t first = (std::max)(a.first(), b.first());
        const size_t last = (std::min)(a.last(), b.last());
        
        return Range(first, last);
    }

    std::optional<Range> intersect(const Range& other) const {
        return intersect(*this, other);
    }

};

inline std::ostream& operator<<(std::ostream& os, const Range& range) {
    os << range.to_string();
    return os;
}

class Ranges {

    static std::vector<Range> clean(const std::vector<Range>& ranges) {
        std::vector<Range> cleaned;
        for (const auto& range : ranges) {
            if (range.valid()) {
                cleaned.push_back(range);
            }
        }
        return cleaned;
    }

    static std::vector<Range> sort(const std::vector<Range>& ranges, bool descending = false) {
        std::vector<Range> sorted = ranges;
        std::sort(sorted.begin(), sorted.end(), 
            [descending](const Range& a, const Range& b) {
                return descending ? a.first() > b.first() : a.first() < b.first();
            });
        return sorted;
    }

    static size_t sum(const std::vector<Range>& ranges) {
        size_t sum = 0;
        for (const auto& range : ranges) {
            sum += range.size();
        }
        return sum;
    }

    static std::vector<Range> unique(const std::vector<Range>& ranges) {
        std::vector<Range> uniqued;

        // Empty check
        if (ranges.empty()) return uniqued;
        
        // Clean and sort
        std::vector<Range> valid_ranges = Ranges::clean(ranges);
        valid_ranges = Ranges::sort(valid_ranges);
        
        // Merge overlapping and adjacent ranges
        uniqued.push_back(valid_ranges[0]);
        for (size_t i = 1; i < valid_ranges.size(); ++i) {
            const Range& one = valid_ranges[i];
            Range& last = uniqued.back();
            if (Range::mergeable(last, one)) {
                if (auto merged = last.merge(one)) {
                    last = merged.value();
                }
            }
            else uniqued.push_back(one);
        }
        
        return uniqued;
    }

    static std::vector<Range> head(const std::vector<Range>& ranges, const size_t count) {
        std::vector<Range> result;
        std::vector<Range> uniqued = unique(ranges);
        if (uniqued.empty()) return result;
        size_t took = 0;
        for (const auto& range : uniqued) {
            const size_t should_take = (std::min)(range.size(), count - took);
            if (should_take == 0) continue;
            result.emplace_back(range.first(), range.first() + should_take);
            took += should_take;
            if (took >= count) break;
        }
        return result;
    }

    static std::vector<Range> tail(const std::vector<Range>& ranges, const size_t count) {
        std::vector<Range> result;
        std::vector<Range> uniqued = unique(ranges);
        uniqued = Ranges::sort(uniqued, true);
        if (uniqued.empty()) return result;
        size_t took = 0;
        for (const auto& range : uniqued) {
            const size_t should_take = (std::min)(range.size(), count - took);
            if (should_take == 0) continue; 
            result.emplace_back(range.last() - should_take + 1, range.last());
            took += should_take;
            if (took >= count) break;
        }
        return result;
    }

        static bool contains(const std::vector<Range>& ranges, size_t value) {
        for (const auto& range : ranges) {
            if (range.contains(value)) return true;
        }
        return false;
    }
    
    static std::vector<Range> add(std::vector<Range> ranges, const Range& new_range) {
        ranges.push_back(new_range);
        return unique(ranges);
    }
    
    static std::vector<Range> remove(const std::vector<Range>& ranges, const Range& to_remove) {
        std::vector<Range> result;
        for (const auto& range : ranges) {
            auto subtracted = range.subtract(to_remove);
            result.insert(result.end(), subtracted.begin(), subtracted.end());
        }
        return unique(result);
    }

};