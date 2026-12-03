#include "models/LinqCollection.hpp"

namespace unciv {

template<typename T>
LinqCollection<T>::LinqCollection(const std::vector<std::unique_ptr<T>>& items) {
    for (const auto& item : items) {
        this->items.push_back(std::unique_ptr<T>(static_cast<T*>(item->clone().release())));
    }
}

template<typename T>
template<typename Predicate>
LinqCollection<T> LinqCollection<T>::where(Predicate predicate) const {
    LinqCollection<T> result;
    for (const auto& item : items) {
        if (predicate(item.get())) {
            result.items.push_back(std::unique_ptr<T>(static_cast<T*>(item->clone().release())));
        }
    }
    return result;
}

template<typename T>
template<typename Func>
auto LinqCollection<T>::select(Func func) const -> LinqCollection<decltype(func(std::declval<T*>()))> {
    using ResultType = decltype(func(std::declval<T*>()));
    LinqCollection<ResultType> result;
    for (const auto& item : items) {
        result.items.push_back(std::unique_ptr<ResultType>(new ResultType(func(item.get()))));
    }
    return result;
}

template<typename T>
T* LinqCollection<T>::firstOrDefault(std::function<bool(const T*)> predicate) const {
    for (const auto& item : items) {
        if (predicate(item.get())) {
            return item.get();
        }
    }
    return nullptr;
}

template<typename T>
T* LinqCollection<T>::lastOrDefault(std::function<bool(const T*)> predicate) const {
    T* last = nullptr;
    for (const auto& item : items) {
        if (predicate(item.get())) {
            last = item.get();
        }
    }
    return last;
}

template<typename T>
int LinqCollection<T>::count(std::function<bool(const T*)> predicate) const {
    int c = 0;
    for (const auto& item : items) {
        if (predicate(item.get())) {
            c++;
        }
    }
    return c;
}

template<typename T>
int LinqCollection<T>::count() const {
    return static_cast<int>(items.size());
}

template<typename T>
bool LinqCollection<T>::any(std::function<bool(const T*)> predicate) const {
    return count(predicate) > 0;
}

template<typename T>
bool LinqCollection<T>::all(std::function<bool(const T*)> predicate) const {
    for (const auto& item : items) {
        if (!predicate(item.get())) {
            return false;
        }
    }
    return true;
}

template<typename T>
T& LinqCollection<T>::operator[](int index) {
    return *items[index];
}

template<typename T>
const T& LinqCollection<T>::operator[](int index) const {
    return *items[index];
}

template<typename T>
void LinqCollection<T>::add(std::unique_ptr<T> item) {
    items.push_back(std::move(item));
}

template<typename T>
void LinqCollection<T>::remove(T* item) {
    items.erase(std::remove_if(items.begin(), items.end(),
        [item](const std::unique_ptr<T>& ptr) { return ptr.get() == item; }), items.end());
}

template<typename T>
void LinqCollection<T>::clear() {
    items.clear();
}

template<typename T>
std::vector<T*> LinqCollection<T>::toVector() const {
    std::vector<T*> result;
    for (const auto& item : items) {
        result.push_back(item.get());
    }
    return result;
}

template<typename T>
std::vector<std::unique_ptr<T>> LinqCollection<T>::toUniqueVector() const {
    std::vector<std::unique_ptr<T>> result;
    for (const auto& item : items) {
        result.push_back(std::unique_ptr<T>(static_cast<T*>(item->clone().release())));
    }
    return result;
}

template<typename T>
nlohmann::json LinqCollection<T>::toJson() const {
    nlohmann::json j = nlohmann::json::array();
    for (const auto& item : items) {
        j.push_back(item->toJson());
    }
    return j;
}

} // namespace unciv