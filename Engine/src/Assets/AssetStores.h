#pragma once

#include "Engine/Core/Core.h"
#include "Assets/AssetStore.h"
#include "Assets/AsyncAssetTraits.h"
#include "Assets/AsyncStore.h"
#include "Assets/DocumentStore.h"
#include "Assets/ModelStore.h"

#include <utility>
#include <vector>

namespace ByteForge::AssetStores
{
    [[nodiscard]] std::vector<Scope<AssetStore>>& Stores();

    template<typename TStore>
    TStore& StoreOf()
    {
        static TStore& store = []() -> TStore&
        {
            auto created = MakeScope<TStore>();
            TStore& result = *created;
            Stores().push_back(std::move(created));
            return result;
        }();
        return store;
    }

    template<typename TAsset>
    DocumentStore<TAsset>& Documents() { return StoreOf<DocumentStore<TAsset>>(); }

    template<typename TAsset>
    AsyncStore<TAsset>& Async() { return StoreOf<AsyncStore<TAsset>>(); }

    inline ModelStore& Models() { return StoreOf<ModelStore>(); }

    template<typename Fn>
    void ForEachStore(Fn&& fn)
    {
        std::vector<Scope<AssetStore>>& stores = Stores();
        const usize count = stores.size();
        for (usize i = 0; i < count; ++i)
            fn(*stores[i]);
    }
}
