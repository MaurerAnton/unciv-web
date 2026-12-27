#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::utils {

/**
 * A binary-heap priority queue of primitive 64-bit signed integers (int64_t),
 * mirroring com.unciv.utils.LongPriorityQueue to minimize heap allocations.
 */
class LongPriorityQueue {
public:
    class NoSuchElementException : public std::out_of_range {
    public:
        using std::out_of_range::out_of_range;
    };

    class IndexOutOfBoundsException : public std::out_of_range {
    public:
        using std::out_of_range::out_of_range;
    };

    class ConcurrentModificationException : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

    class IllegalStateException : public std::logic_error {
    public:
        using std::logic_error::logic_error;
    };

    // Mirrors companion object Comparator interface.
    class Comparator {
    public:
        virtual ~Comparator() = default;
        virtual int operator()(std::int64_t a, std::int64_t b) const = 0;
    };

    // Mirrors companion object DefaultComparator (ascending order).
    class DefaultComparator final : public Comparator {
    public:
        int operator()(std::int64_t a, std::int64_t b) const override;
        static std::shared_ptr<const Comparator> instance();
    };

    // Adapter allowing a lambda or std::function to be used as a Comparator.
    class FunctionComparator final : public Comparator {
    public:
        explicit FunctionComparator(std::function<int(std::int64_t, std::int64_t)> fn);
        int operator()(std::int64_t a, std::int64_t b) const override;

    private:
        std::function<int(std::int64_t, std::int64_t)> fn_;
    };

    // Fail-fast mutable iterator mirroring Kotlin LongPriorityQueue.Iterator.
    class Iterator {
    public:
        explicit Iterator(LongPriorityQueue* owner, int mutSnapshot);

        bool hasNext() const;
        std::int64_t next();
        void remove();

        std::vector<std::int64_t> toList();

    private:
        LongPriorityQueue* owner_ = nullptr;
        int mutSnapshot_ = 0;
        int index_ = -1;
        bool canRemove_ = false;
    };

    // Fail-fast read-only iterator for const LongPriorityQueue instances.
    class ConstIterator {
    public:
        explicit ConstIterator(const LongPriorityQueue* owner, int mutSnapshot);

        bool hasNext() const;
        std::int64_t next();

        std::vector<std::int64_t> toList();

    private:
        const LongPriorityQueue* owner_ = nullptr;
        int mutSnapshot_ = 0;
        int index_ = -1;
    };

    // Spliterator mirroring java.util.Spliterator.OfLong and LongPriorityQueue.Spliterator.
    class Spliterator {
    public:
        static constexpr int SIZED = 0x00000040;
        static constexpr int NONNULL = 0x00000100;
        static constexpr int IMMUTABLE = 0x00000400;
        static constexpr int CONCURRENT = 0x00001000;
        static constexpr int SUBSIZED = 0x00004000;

        Spliterator(const LongPriorityQueue* owner, int index, int endIndex, int mutSnapshot);

        bool tryAdvance(const std::function<void(std::int64_t)>& action);
        void forEachRemaining(const std::function<void(std::int64_t)>& action);
        std::optional<Spliterator> trySplit();
        std::int64_t estimateSize() const;
        int characteristics() const;

        int index() const { return index_; }
        int endIndex() const { return endIndex_; }
        int mutSnapshot() const { return mutSnapshot_; }

    private:
        const LongPriorityQueue* owner_ = nullptr;
        int index_ = -1;
        int endIndex_ = -1;
        int mutSnapshot_ = 0;
    };

    // Lightweight stream wrapper mirroring java.util.stream.LongStream returned by stream()/parallelStream().
    class LongStream {
    public:
        explicit LongStream(Spliterator spliterator, bool parallel = false);

        bool isParallel() const { return parallel_; }
        LongStream parallel() const;
        LongStream sequential() const;

        LongStream filter(std::function<bool(std::int64_t)> predicate) const;
        LongStream map(std::function<std::int64_t(std::int64_t)> mapper) const;

        void forEach(const std::function<void(std::int64_t)>& action) const;
        std::vector<std::int64_t> toList() const;
        std::vector<std::int64_t> toArray() const;
        std::int64_t count() const;
        std::int64_t sum() const;
        std::optional<std::int64_t> min() const;
        std::optional<std::int64_t> max() const;
        std::optional<std::int64_t> findFirst() const;
        bool anyMatch(const std::function<bool(std::int64_t)>& predicate) const;
        bool allMatch(const std::function<bool(std::int64_t)>& predicate) const;
        bool noneMatch(const std::function<bool(std::int64_t)>& predicate) const;
        Spliterator spliterator() const { return spliterator_; }

    private:
        struct Stage {
            enum class Kind { Filter, Map };
            Kind kind;
            std::function<bool(std::int64_t)> filterFn;
            std::function<std::int64_t(std::int64_t)> mapFn;
        };

        Spliterator spliterator_;
        bool parallel_ = false;
        std::vector<Stage> stages_;
    };

    explicit LongPriorityQueue(
        int initialCapacity = 100,
        std::shared_ptr<const Comparator> comparator = DefaultComparator::instance());

    explicit LongPriorityQueue(
        std::span<const std::int64_t> c,
        std::shared_ptr<const Comparator> comparator = DefaultComparator::instance());

    explicit LongPriorityQueue(
        const std::vector<std::int64_t>& c,
        std::shared_ptr<const Comparator> comparator = DefaultComparator::instance());

    LongPriorityQueue(
        std::initializer_list<std::int64_t> c,
        std::shared_ptr<const Comparator> comparator = DefaultComparator::instance());

    template <typename Iterable>
        requires (!std::is_same_v<std::decay_t<Iterable>, LongPriorityQueue> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::vector<std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::span<const std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::initializer_list<std::int64_t>> &&
                  requires(const Iterable& container) {
                      std::begin(container);
                      std::end(container);
                      { *std::begin(container) } -> std::convertible_to<std::int64_t>;
                  })
    explicit LongPriorityQueue(
        const Iterable& c,
        std::shared_ptr<const Comparator> comparator = DefaultComparator::instance())
        : LongPriorityQueue(static_cast<int>(std::distance(std::begin(c), std::end(c))),
                            std::move(comparator)) {
        addAll(c);
    }

    LongPriorityQueue(const LongPriorityQueue&) = default;
    LongPriorityQueue& operator=(const LongPriorityQueue&) = default;
    LongPriorityQueue(LongPriorityQueue&&) noexcept = default;
    LongPriorityQueue& operator=(LongPriorityQueue&&) noexcept = default;
    ~LongPriorityQueue() = default;

    const std::shared_ptr<const Comparator>& comparator() const { return comparator_; }

    void clear();

    int size() const { return size_; }
    bool isEmpty() const { return size_ == 0; }
    bool isNotEmpty() const { return size_ != 0; }
    bool empty() const { return size_ == 0; }

    std::int64_t element() const;
    std::int64_t get(int index) const;
    std::int64_t operator[](int index) const { return get(index); }

    bool contains(std::int64_t value) const;
    bool containsAll(std::span<const std::int64_t> c) const;
    bool containsAll(const std::vector<std::int64_t>& c) const;
    bool containsAll(std::initializer_list<std::int64_t> c) const;

    template <typename Iterable>
        requires (!std::is_same_v<std::decay_t<Iterable>, std::vector<std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::span<const std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::initializer_list<std::int64_t>> &&
                  requires(const Iterable& container) {
                      std::begin(container);
                      std::end(container);
                      { *std::begin(container) } -> std::convertible_to<std::int64_t>;
                  })
    bool containsAll(const Iterable& c) const {
        for (const auto& item : c) {
            if (!contains(static_cast<std::int64_t>(item))) return false;
        }
        return true;
    }

    void plus(std::int64_t value) { add(value); }
    LongPriorityQueue& operator+=(std::int64_t value) {
        add(value);
        return *this;
    }

    void add(std::int64_t value);
    bool offer(std::int64_t value);

    bool addAll(std::span<const std::int64_t> c);
    bool addAll(const std::vector<std::int64_t>& c);
    bool addAll(std::initializer_list<std::int64_t> c);

    template <typename Iterable>
        requires (!std::is_same_v<std::decay_t<Iterable>, std::vector<std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::span<const std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::initializer_list<std::int64_t>> &&
                  requires(const Iterable& container) {
                      std::begin(container);
                      std::end(container);
                      { *std::begin(container) } -> std::convertible_to<std::int64_t>;
                  })
    bool addAll(const Iterable& c) {
        ++mutCounter_;
        const int oldSize = size_;
        const int count = static_cast<int>(std::distance(std::begin(c), std::end(c)));
        if (size_ + count > static_cast<int>(queue_.size())) {
            resize(size_ + count);
        }
        for (const auto& item : c) {
            queue_[static_cast<std::size_t>(size_++)] = static_cast<std::int64_t>(item);
        }
        // Maintain min-heap invariant across all appended elements.
        for (int i = oldSize; i < size_; ++i) {
            bubbleUp(i);
        }
        ++mutCounter_;
        return size_ != oldSize;
    }

    std::optional<std::int64_t> peek() const;
    std::int64_t poll();

    bool minus(std::int64_t value) { return remove(value); }
    LongPriorityQueue& operator-=(std::int64_t value) {
        remove(value);
        return *this;
    }

    bool remove(std::int64_t value);
    bool removeAll(std::span<const std::int64_t> c);
    bool removeAll(const std::vector<std::int64_t>& c);
    bool removeAll(std::initializer_list<std::int64_t> c);

    template <typename Iterable>
        requires (!std::is_same_v<std::decay_t<Iterable>, std::vector<std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::span<const std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::initializer_list<std::int64_t>> &&
                  requires(const Iterable& container) {
                      std::begin(container);
                      std::end(container);
                      { *std::begin(container) } -> std::convertible_to<std::int64_t>;
                  })
    bool removeAll(const Iterable& c) {
        std::vector<std::int64_t> items;
        items.reserve(static_cast<std::size_t>(std::distance(std::begin(c), std::end(c))));
        for (const auto& item : c) {
            items.push_back(static_cast<std::int64_t>(item));
        }
        return removeAll(std::span<const std::int64_t>(items));
    }

    bool removeIf(const std::function<bool(std::int64_t)>& predicate);

    bool retainAll(std::span<const std::int64_t> c);
    bool retainAll(const std::vector<std::int64_t>& c);
    bool retainAll(std::initializer_list<std::int64_t> c);

    template <typename Iterable>
        requires (!std::is_same_v<std::decay_t<Iterable>, std::vector<std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::span<const std::int64_t>> &&
                  !std::is_same_v<std::decay_t<Iterable>, std::initializer_list<std::int64_t>> &&
                  requires(const Iterable& container) {
                      std::begin(container);
                      std::end(container);
                      { *std::begin(container) } -> std::convertible_to<std::int64_t>;
                  })
    bool retainAll(const Iterable& c) {
        std::vector<std::int64_t> items;
        items.reserve(static_cast<std::size_t>(std::distance(std::begin(c), std::end(c))));
        for (const auto& item : c) {
            items.push_back(static_cast<std::int64_t>(item));
        }
        return retainAll(std::span<const std::int64_t>(items));
    }

    std::vector<std::int64_t> toArray() const;
    std::vector<std::int64_t> toArray(std::vector<std::int64_t>& array) const;

    LongPriorityQueue clone() const;

    bool equals(const LongPriorityQueue& other) const;
    bool operator==(const LongPriorityQueue& other) const { return equals(other); }
    bool operator!=(const LongPriorityQueue& other) const { return !equals(other); }

    std::int32_t hashCode() const;
    std::string toString() const;

    template <typename Action>
        requires std::invocable<Action&, std::int64_t>
    void forEach(Action&& action) const {
        for (int i = 0; i < size_; ++i) {
            std::invoke(action, queue_[static_cast<std::size_t>(i)]);
        }
    }

    Iterator iterator();
    ConstIterator iterator() const;

    Spliterator spliterator() const;
    LongStream stream() const;
    LongStream parallelStream() const;

    // C++ range-based for support over the active heap backing storage [0, size).
    const std::int64_t* begin() const { return queue_.data(); }
    const std::int64_t* end() const { return queue_.data() + size_; }
    const std::int64_t* cbegin() const { return queue_.data(); }
    const std::int64_t* cend() const { return queue_.data() + size_; }

private:
    void resizeUp();
    void resize(int newSize);
    int bubbleUp(int initialIndex);
    int fillHole(int startIndex);
    void swap(int i, int j);

    std::shared_ptr<const Comparator> comparator_;
    std::vector<std::int64_t> queue_;
    int size_ = 0;
    int mutCounter_ = 0;
};

} // namespace unciv::utils
