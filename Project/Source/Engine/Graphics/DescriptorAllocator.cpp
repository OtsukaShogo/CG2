#include "DescriptorAllocator.h"
#include <cassert>
#include <cstdlib>
#include <string>

#include "Core/DebugUtil.h"

namespace Engine {

void DescriptorAllocator::Initialize(uint32_t capacity, uint32_t firstIndex) {
	capacity_ = capacity;
	firstIndex_ = firstIndex;
	nextIndex_ = firstIndex;
	usedCount_ = 0;
	freeList_ = {}; // std::queue には clear() がないので、空のキューで置き換える
	inUse_.assign(capacity, false);
}

uint32_t DescriptorAllocator::Allocate() {
	uint32_t index;
	if (!freeList_.empty()) {
		// 空きリストから、先に解放された番号を取り出す
		index = freeList_.front();
		freeList_.pop();
	} else if (nextIndex_ < capacity_) {
		index = nextIndex_++;
	} else {
		// Releaseビルドでも原因が分かるよう、必ずログを残して止める
		DebugUtil::Log("[DescriptorAllocator] SRVディスクリプタヒープが枯渇しました (capacity=" +
			std::to_string(capacity_) + ")\n");
		assert(false && "SRV descriptor heap exhausted");
		std::abort();
	}

	inUse_[index] = true;
	++usedCount_;
	return index;
}

void DescriptorAllocator::Free(uint32_t index) {
	// 範囲外・未確保・二重解放は無視する（Initialize後に古いハンドルが解放された場合など）
	if (index < firstIndex_ || index >= capacity_ || !inUse_[index]) {
		return;
	}
	inUse_[index] = false;
	--usedCount_;
	freeList_.push(index); // 空きリストに追加する
}

} // namespace Engine
