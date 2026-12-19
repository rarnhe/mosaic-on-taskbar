#pragma once
#include <algorithm>
#include <memory>
#include <vector>

namespace glyphs {
// Thread-confined LRU. Keep only short strings, never any Composition visuals.
template<class T> class Cache {
    using Item=std::shared_ptr<const T>;
    std::vector<Item> items;
public:
    static Cache& current() {static thread_local Cache store;return store;}
    void clear() {items.clear();}
    template<class Match> Item find(Match matches) {
        auto i=std::find_if(items.begin(),items.end(),[&](auto const& v){return matches(*v);});
        if (i==items.end()) return {};
        std::rotate(items.begin(),i,i+1);
        return items.front();
    }
    void remember(Item const& item) {
        if (item->text.size()>128) return;
        if (items.size()==16) items.pop_back();
        items.insert(items.begin(),item);
    }
};
}
