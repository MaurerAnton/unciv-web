#include "unciv/utils/LongPriorityQueue.hpp"

#include <limits>
#include <unordered_set>

namespace unciv::utils {

int LongPriorityQueue::DefaultComparator::operator()(std::int64_t a, std::int64_t b) const {
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

std::shared_ptr<const LongPriorityQueue::Comparator> LongPriorityQueue::DefaultComparator::instance() {
    static const std::shared_ptr<const Comparator> singleton =
        std::make_shared<DefaultComparator>();
    return singleton;
}

LongPriorityQueue::FunctionComparator::FunctionComparator(
    std::function<int(std::int64_t, std::int64_t)> fn)
    : fn_(std::move(fn)) {
    if (!fn_) {
        throw std::invalid_argument("FunctionComparator requires a non-null comparator function.");
    }
}

int LongPriorityQueue::FunctionComparator::operator()(std::int64_t a, std::int64_t b) const {
    return fn_(a, b);
}

LongPriorityQueue::LongPriorityQueue(
    int initialCapacity,
    std::shared_ptr<const Comparator> comparator)
    : comparator_(comparator ? std::move(comparator) : DefaultComparator::instance()),
      queue_(initialCapacity >= 0 ? static_cast<std::size_t>(initialCapacity) : 0U, 0LL),
      size_(0),
      mutCounter_(0) {
    if (initialCapacity < 0) {
        throw std::invalid_argument("Initial capacity must be non-negative.");
    }
}

LongPriorityQueue::LongPriorityQueue(
    std::span<const std::int64_t> c,
    std::shared_ptr<const Comparator> comparator)
    : LongPriorityQueue(static_cast<int>(c.size()), std::move(comparator)) {
    addAll(c);
}

LongPriorityQueue::LongPriorityQueue(
    const std::vector<std::int64_t>& c,
    std::shared_ptr<const Comparator> comparator)
    : LongPriorityQueue(static_cast<int>(c.size()), std::move(comparator)) {
    addAll(c);
}

LongPriorityQueue::LongPriorityQueue(
    std::initializer_list<std::int64_t> c,
    std::shared_ptr<const Comparator> comparator)
    : LongPriorityQueue(static_cast<int>(c.size()), std::move(comparator)) {
    addAll(c);
}

void LongPriorityQueue::clear() {
    size_ = 0;
    ++mutCounter_;
}

std::int64_t LongPriorityQueue::element() const {
    if (size_ == 0) {
        throw NoSuchElementException("Priority queue is empty.");
    }
    return queue_[0];
}

std::int64_t LongPriorityQueue::get(int index) const {
    if (index < 0 || index >= size_) {
        throw IndexOutOfBoundsException(
            "Index " + std::to_string(index) +
            " out of bounds for priority queue of size " + std::to_string(size_) + ".");
    }
    return queue_[static_cast<std::size_t>(index)];
}

bool LongPriorityQueue::contains(std::int64_t value) const {
    for (int i = 0; i < size_; ++i) {
        if (queue_[static_cast<std::size_t>(i)] == value) {
            return true;
        }
    }
    return false;
}

bool LongPriorityQueue::containsAll(std::span<const std::int64_t> c) const {
    for (std::int64_t item : c) {
        if (!contains(item)) return false;
    }
    return true;
}

bool LongPriorityQueue::containsAll(const std::vector<std::int64_t>& c) const {
    return containsAll(std::span<const std::int64_t>(c));
}

bool LongPriorityQueue::containsAll(std::initializer_list<std::int64_t> c) const {
    return containsAll(std::span<const std::int64_t>(c.begin(), c.size()));
}

void LongPriorityQueue::add(std::int64_t value) {
    if (size_ == static_cast<int>(queue_.size())) {
        resizeUp();
    }
    queue_[static_cast<std::size_t>(size_)] = value;
    ++size_;
    bubbleUp(size_ - 1);
    ++mutCounter_;
}

bool LongPriorityQueue::offer(std::int64_t value) {
    add(value);
    return true;
}

bool LongPriorityQueue::addAll(std::span<const std::int64_t> c) {
    ++mutCounter_;
    const int oldSize = size_;
    const int addCount = static_cast<int>(c.size());
    if (size_ + addCount > static_cast<int>(queue_.size())) {
        resize(size_ + addCount);
    }
    if (addCount > 0) {
        std::copy(c.begin(), c.end(), queue_.begin() + size_);
        size_ += addCount;
    }
    // Bubble each appended element into position; 50% do not bubble at all, 25% bubble once, etc.
    for (int i = oldSize; i < size_; ++i) {
        bubbleUp(i);
    }
    ++mutCounter_;
    return size_ != oldSize;
}

bool LongPriorityQueue::addAll(const std::vector<std::int64_t>& c) {
    return addAll(std::span<const std::int64_t>(c));
}

bool LongPriorityQueue::addAll(std::initializer_list<std::int64_t> c) {
    return addAll(std::span<const std::int64_t>(c.begin(), c.size()));
}

std::optional<std::int64_t> LongPriorityQueue::peek() const {
    if (size_ > 0) {
        return queue_[0];
    }
    return std::nullopt;
}

std::int64_t LongPriorityQueue::poll() {
    if (size_ == 0) {
        throw NoSuchElementException("Priority queue is empty.");
    }
    const std::int64_t top = queue_[0];
    fillHole(0);
    ++mutCounter_;
    return top;
}

bool LongPriorityQueue::remove(std::int64_t value) {
    if (size_ == 0) return false;
    for (int i = 0; i < size_; ++i) {
        if (queue_[static_cast<std::size_t>(i)] == value) {
            fillHole(i);
            ++mutCounter_;
            return true;
        }
    }
    return false;
}

bool LongPriorityQueue::removeAll(std::span<const std::int64_t> c) {
    ++mutCounter_;
    if (static_cast<int>(c.size()) > size_) {
        std::unordered_set<std::int64_t> lookup(c.begin(), c.end());
        return removeIf([&lookup](std::int64_t v) { return lookup.find(v) != lookup.end(); });
    }
    bool modified = false;
    for (std::int64_t item : c) {
        if (remove(item)) {
            modified = true;
        }
    }
    ++mutCounter_;
    return modified;
}

bool LongPriorityQueue::removeAll(const std::vector<std::int64_t>& c) {
    return removeAll(std::span<const std::int64_t>(c));
}

bool LongPriorityQueue::removeAll(std::initializer_list<std::int64_t> c) {
    return removeAll(std::span<const std::int64_t>(c.begin(), c.size()));
}

bool LongPriorityQueue::removeIf(const std::function<bool(std::int64_t)>& predicate) {
    ++mutCounter_;
    bool modified = false;
    int i = 0;
    while (i < size_) {
        if (predicate(queue_[static_cast<std::size_t>(i)])) {
            const int landed = fillHole(i);
            modified = true;
            // Re-check from the earliest modified index if bubbling moved the replacement upward.
            if (landed >= 0 && landed < i) {
                i = landed;
            }
            // Do not increment i, as a replacement element now occupies index i.
        } else {
            ++i;
        }
    }
    ++mutCounter_;
    return modified;
}

bool LongPriorityQueue::retainAll(std::span<const std::int64_t> c) {
    std::unordered_set<std::int64_t> lookup(c.begin(), c.end());
    return removeIf([&lookup](std::int64_t v) { return lookup.find(v) == lookup.end(); });
}

bool LongPriorityQueue::retainAll(const std::vector<std::int64_t>& c) {
    return retainAll(std::span<const std::int64_t>(c));
}

bool LongPriorityQueue::retainAll(std::initializer_list<std::int64_t> c) {
    return retainAll(std::span<const std::int64_t>(c.begin(), c.size()));
}

void LongPriorityQueue::resizeUp() {
    const int curCap = static_cast<int>(queue_.size());
    resize(curCap * 3 / 2 + 1);
}

void LongPriorityQueue::resize(int newSize) {
    if (newSize < size_) {
        newSize = size_;
    }
    queue_.resize(static_cast<std::size_t>(newSize), 0LL);
}

int LongPriorityQueue::bubbleUp(int initialIndex) {
    int index = initialIndex;
    while (index > 0) {
        const int parentIndex = (index - 1) / 2;
        if ((*comparator_)(queue_[static_cast<std::size_t>(parentIndex)],
                           queue_[static_cast<std::size_t>(index)]) < 0) {
            break;
        }
        swap(parentIndex, index);
        index = parentIndex;
    }
    return index;
}

int LongPriorityQueue::fillHole(int startIndex) {
    int index = startIndex;
    // Bubble least child recursively to fill the hole.
    while (true) {
        const int child1 = index * 2 + 1;
        const int child2 = index * 2 + 2;
        if (child1 >= size_) {
            break;
        }
        if (child2 >= size_) {
            queue_[static_cast<std::size_t>(index)] = queue_[static_cast<std::size_t>(child1)];
            break;
        }
        if ((*comparator_)(queue_[static_cast<std::size_t>(child1)],
                           queue_[static_cast<std::size_t>(child2)]) <= 0) {
            queue_[static_cast<std::size_t>(index)] = queue_[static_cast<std::size_t>(child1)];
            index = child1;
        } else {
            queue_[static_cast<std::size_t>(index)] = queue_[static_cast<std::size_t>(child2)];
            index = child2;
        }
    }
    // If index is the last element, just reduce size.
    if (index == size_ - 1) {
        --size_;
        return -1;
    }
    // Otherwise, we still have a hole in the last layer, not at the end.
    // Move the last item to the hole, and bubble it up if needed.
    queue_[static_cast<std::size_t>(index)] = queue_[static_cast<std::size_t>(size_ - 1)];
    queue_[static_cast<std::size_t>(size_ - 1)] = (std::numeric_limits<std::int64_t>::min)();
    --size_;
    return bubbleUp(index);
}

void LongPriorityQueue::swap(int i, int j) {
    const std::int64_t temp = queue_[static_cast<std::size_t>(i)];
    queue_[static_cast<std::size_t>(i)] = queue_[static_cast<std::size_t>(j)];
    queue_[static_cast<std::size_t>(j)] = temp;
}

std::vector<std::int64_t> LongPriorityQueue::toArray() const {
    return std::vector<std::int64_t>(queue_.begin(), queue_.begin() + size_);
}

std::vector<std::int64_t> LongPriorityQueue::toArray(std::vector<std::int64_t>& array) const {
    if (static_cast<int>(array.size()) >= size_) {
        std::copy(queue_.begin(), queue_.begin() + size_, array.begin());
        return array;
    }
    std::vector<std::int64_t> newArray(static_cast<std::size_t>(size_));
    std::copy(queue_.begin(), queue_.begin() + size_, newArray.begin());
    return newArray;
}

LongPriorityQueue LongPriorityQueue::clone() const {
    LongPriorityQueue c(size_, comparator_);
    if (size_ > 0) {
        std::copy(queue_.begin(), queue_.begin() + size_, c.queue_.begin());
    }
    c.size_ = size_;
    return c;
}

bool LongPriorityQueue::equals(const LongPriorityQueue& other) const {
    if (comparator_ != other.comparator_) return false;
    if (size_ != other.size_) return false;
    for (int i = 0; i < size_; ++i) {
        if (queue_[static_cast<std::size_t>(i)] != other.queue_[static_cast<std::size_t>(i)]) {
            return false;
        }
    }
    return true;
}

std::int32_t LongPriorityQueue::hashCode() const {
    // Mirrors Java Objects.hash(comparator) followed by Objects.hash(hash, queue[i]).
    const std::uint64_t compPtrHash =
        static_cast<std::uint64_t>(std::hash<const Comparator*>{}(comparator_.get()));
    std::uint32_t hash = 31U + static_cast<std::uint32_t>(compPtrHash ^ (compPtrHash >> 32));
    for (int i = 0; i < size_; ++i) {
        const std::uint64_t v = static_cast<std::uint64_t>(queue_[static_cast<std::size_t>(i)]);
        const std::uint32_t elemHash = static_cast<std::uint32_t>(v ^ (v >> 32));
        // Objects.hash(hash, queue[i]) = 31 * (31 * 1 + hash) + elemHash
        hash = 31U * (31U + hash) + elemHash;
    }
    return static_cast<std::int32_t>(hash);
}

std::string LongPriorityQueue::toString() const {
    return "LongPriorityQueue[size=" + std::to_string(size_) +
           " top=" + (size_ > 0 ? std::to_string(queue_[0]) : std::string("null")) + "]";
}

LongPriorityQueue::Iterator LongPriorityQueue::iterator() {
    return Iterator(this, mutCounter_);
}

LongPriorityQueue::ConstIterator LongPriorityQueue::iterator() const {
    return ConstIterator(this, mutCounter_);
}

LongPriorityQueue::Iterator::Iterator(LongPriorityQueue* owner, int mutSnapshot)
    : owner_(owner), mutSnapshot_(mutSnapshot), index_(-1), canRemove_(false) {}

bool LongPriorityQueue::Iterator::hasNext() const {
    if (mutSnapshot_ != owner_->mutCounter_) {
        throw ConcurrentModificationException("Priority queue modified during iteration.");
    }
    return index_ < owner_->size_ - 1;
}

std::int64_t LongPriorityQueue::Iterator::next() {
    if (mutSnapshot_ != owner_->mutCounter_) {
        throw ConcurrentModificationException("Priority queue modified during iteration.");
    }
    if (index_ >= owner_->size_ - 1) {
        throw NoSuchElementException("No more elements in priority queue.");
    }
    ++index_;
    canRemove_ = true;
    return owner_->queue_[static_cast<std::size_t>(index_)];
}

void LongPriorityQueue::Iterator::remove() {
    if (mutSnapshot_ != owner_->mutCounter_) {
        throw ConcurrentModificationException("Priority queue modified during iteration.");
    }
    if (!canRemove_ || index_ < 0) {
        throw IllegalStateException("Cannot remove element before calling next().");
    }
    owner_->fillHole(index_);
    ++owner_->mutCounter_;
    ++mutSnapshot_;
    canRemove_ = false;
}

std::vector<std::int64_t> LongPriorityQueue::Iterator::toList() {
    std::vector<std::int64_t> out;
    while (hasNext()) {
        out.push_back(next());
    }
    return out;
}

LongPriorityQueue::ConstIterator::ConstIterator(const LongPriorityQueue* owner, int mutSnapshot)
    : owner_(owner), mutSnapshot_(mutSnapshot), index_(-1) {}

bool LongPriorityQueue::ConstIterator::hasNext() const {
    if (mutSnapshot_ != owner_->mutCounter_) {
        throw ConcurrentModificationException("Priority queue modified during iteration.");
    }
    return index_ < owner_->size_ - 1;
}

std::int64_t LongPriorityQueue::ConstIterator::next() {
    if (mutSnapshot_ != owner_->mutCounter_) {
        throw ConcurrentModificationException("Priority queue modified during iteration.");
    }
    if (index_ >= owner_->size_ - 1) {
        throw NoSuchElementException("No more elements in priority queue.");
    }
    ++index_;
    return owner_->queue_[static_cast<std::size_t>(index_)];
}

std::vector<std::int64_t> LongPriorityQueue::ConstIterator::toList() {
    std::vector<std::int64_t> out;
    while (hasNext()) {
        out.push_back(next());
    }
    return out;
}

LongPriorityQueue::Spliterator LongPriorityQueue::spliterator() const {
    return Spliterator(this, -1, size_ - 1, mutCounter_);
}

LongPriorityQueue::Spliterator::Spliterator(
    const LongPriorityQueue* owner,
    int index,
    int endIndex,
    int mutSnapshot)
    : owner_(owner), index_(index), endIndex_(endIndex), mutSnapshot_(mutSnapshot) {}

bool LongPriorityQueue::Spliterator::tryAdvance(const std::function<void(std::int64_t)>& action) {
    if (mutSnapshot_ != owner_->mutCounter_) {
        throw ConcurrentModificationException("Priority queue modified during iteration.");
    }
    if (index_ >= endIndex_) {
        return false;
    }
    ++index_;
    if (action) {
        action(owner_->queue_[static_cast<std::size_t>(index_)]);
    }
    return true;
}

void LongPriorityQueue::Spliterator::forEachRemaining(
    const std::function<void(std::int64_t)>& action) {
    while (tryAdvance(action)) {
    }
}

std::optional<LongPriorityQueue::Spliterator> LongPriorityQueue::Spliterator::trySplit() {
    if (mutSnapshot_ != owner_->mutCounter_) {
        throw ConcurrentModificationException("Priority queue modified during iteration.");
    }
    if (endIndex_ - index_ < 2) {
        return std::nullopt;
    }
    const int mid = index_ + (endIndex_ - index_) / 2;
    Spliterator split(owner_, mid, endIndex_, mutSnapshot_);
    endIndex_ = mid;
    return split;
}

std::int64_t LongPriorityQueue::Spliterator::estimateSize() const {
    return static_cast<std::int64_t>(endIndex_) - static_cast<std::int64_t>(index_);
}

int LongPriorityQueue::Spliterator::characteristics() const {
    return SIZED | NONNULL | IMMUTABLE | CONCURRENT | SUBSIZED;
}

LongPriorityQueue::LongStream::LongStream(Spliterator spliterator, bool parallel)
    : spliterator_(spliterator), parallel_(parallel) {}

LongPriorityQueue::LongStream LongPriorityQueue::LongStream::parallel() const {
    LongStream copy = *this;
    copy.parallel_ = true;
    return copy;
}

LongPriorityQueue::LongStream LongPriorityQueue::LongStream::sequential() const {
    LongStream copy = *this;
    copy.parallel_ = false;
    return copy;
}

LongPriorityQueue::LongStream LongPriorityQueue::LongStream::filter(
    std::function<bool(std::int64_t)> predicate) const {
    LongStream copy = *this;
    copy.stages_.push_back(Stage{Stage::Kind::Filter, std::move(predicate), {}});
    return copy;
}

LongPriorityQueue::LongStream LongPriorityQueue::LongStream::map(
    std::function<std::int64_t(std::int64_t)> mapper) const {
    LongStream copy = *this;
    copy.stages_.push_back(Stage{Stage::Kind::Map, {}, std::move(mapper)});
    return copy;
}

void LongPriorityQueue::LongStream::forEach(
    const std::function<void(std::int64_t)>& action) const {
    Spliterator sp = spliterator_;
    sp.forEachRemaining([this, &action](std::int64_t v) {
        std::int64_t cur = v;
        for (const auto& stage : stages_) {
            if (stage.kind == Stage::Kind::Filter) {
                if (stage.filterFn && !stage.filterFn(cur)) return;
            } else if (stage.kind == Stage::Kind::Map) {
                if (stage.mapFn) cur = stage.mapFn(cur);
            }
        }
        if (action) action(cur);
    });
}

std::vector<std::int64_t> LongPriorityQueue::LongStream::toList() const {
    std::vector<std::int64_t> out;
    const std::int64_t est = spliterator_.estimateSize();
    if (est > 0 && stages_.empty()) {
        out.reserve(static_cast<std::size_t>(est));
    }
    forEach([&out](std::int64_t v) { out.push_back(v); });
    return out;
}

std::vector<std::int64_t> LongPriorityQueue::LongStream::toArray() const {
    return toList();
}

std::int64_t LongPriorityQueue::LongStream::count() const {
    std::int64_t total = 0;
    forEach([&total](std::int64_t) { ++total; });
    return total;
}

std::int64_t LongPriorityQueue::LongStream::sum() const {
    std::int64_t total = 0;
    forEach([&total](std::int64_t v) { total += v; });
    return total;
}

std::optional<std::int64_t> LongPriorityQueue::LongStream::min() const {
    std::optional<std::int64_t> best;
    forEach([&best](std::int64_t v) {
        if (!best.has_value() || v < *best) best = v;
    });
    return best;
}

std::optional<std::int64_t> LongPriorityQueue::LongStream::max() const {
    std::optional<std::int64_t> best;
    forEach([&best](std::int64_t v) {
        if (!best.has_value() || v > *best) best = v;
    });
    return best;
}

std::optional<std::int64_t> LongPriorityQueue::LongStream::findFirst() const {
    Spliterator sp = spliterator_;
    std::optional<std::int64_t> found;
    while (!found.has_value()) {
        const bool advanced = sp.tryAdvance([this, &found](std::int64_t v) {
            std::int64_t cur = v;
            for (const auto& stage : stages_) {
                if (stage.kind == Stage::Kind::Filter) {
                    if (stage.filterFn && !stage.filterFn(cur)) return;
                } else if (stage.kind == Stage::Kind::Map) {
                    if (stage.mapFn) cur = stage.mapFn(cur);
                }
            }
            found = cur;
        });
        if (!advanced) break;
    }
    return found;
}

bool LongPriorityQueue::LongStream::anyMatch(
    const std::function<bool(std::int64_t)>& predicate) const {
    Spliterator sp = spliterator_;
    bool matched = false;
    while (!matched) {
        const bool advanced = sp.tryAdvance([this, &predicate, &matched](std::int64_t v) {
            std::int64_t cur = v;
            for (const auto& stage : stages_) {
                if (stage.kind == Stage::Kind::Filter) {
                    if (stage.filterFn && !stage.filterFn(cur)) return;
                } else if (stage.kind == Stage::Kind::Map) {
                    if (stage.mapFn) cur = stage.mapFn(cur);
                }
            }
            if (predicate && predicate(cur)) matched = true;
        });
        if (!advanced) break;
    }
    return matched;
}

bool LongPriorityQueue::LongStream::allMatch(
    const std::function<bool(std::int64_t)>& predicate) const {
    Spliterator sp = spliterator_;
    bool allOk = true;
    while (allOk) {
        const bool advanced = sp.tryAdvance([this, &predicate, &allOk](std::int64_t v) {
            std::int64_t cur = v;
            for (const auto& stage : stages_) {
                if (stage.kind == Stage::Kind::Filter) {
                    if (stage.filterFn && !stage.filterFn(cur)) return;
                } else if (stage.kind == Stage::Kind::Map) {
                    if (stage.mapFn) cur = stage.mapFn(cur);
                }
            }
            if (predicate && !predicate(cur)) allOk = false;
        });
        if (!advanced) break;
    }
    return allOk;
}

bool LongPriorityQueue::LongStream::noneMatch(
    const std::function<bool(std::int64_t)>& predicate) const {
    return !anyMatch(predicate);
}

LongPriorityQueue::LongStream LongPriorityQueue::stream() const {
    return LongStream(spliterator(), false);
}

LongPriorityQueue::LongStream LongPriorityQueue::parallelStream() const {
    return stream().parallel();
}

} // namespace unciv::utils
