#include "PageReplacement.hpp"
#include <algorithm>

namespace vmem {

PageReplacementAlgorithm::PageReplacementAlgorithm(size_t frames, const std::string& name)
    : frameCapacity(frames), currentStep(0), recordFrames(false) {
    if (frames == 0) {
        throw std::invalid_argument("Number of frames must be at least 1");
    }
    metrics.algorithmName = name;
    metrics.frameCount = frames;
    resetFreeFrames();
}

void PageReplacementAlgorithm::runSimulation(const std::vector<MemoryReference>& references,
                                             std::vector<AccessResult>* traceLog) {
    reset();
    setFutureReferences(references);
    recordFrames = (traceLog != nullptr); // only copy frame lists when someone will print them
    for (size_t i = 0; i < references.size(); ++i) {
        currentStep = i;
        AccessResult res = access(references[i].page, references[i].type);
        if (traceLog) traceLog->push_back(res);
    }
    recordFrames = false;
    metrics.calculate();
}

// -------------------------------------------------------------
// FIFO Implementation
// -------------------------------------------------------------
FIFOReplacement::FIFOReplacement(size_t frameCount)
    : PageReplacementAlgorithm(frameCount, "FIFO"),
      frames(frameCount, -1),
      frameDirty(frameCount, false) {}

void FIFOReplacement::reset() {
    arrivalList.clear();
    pageMap.clear();
    std::fill(frames.begin(), frames.end(), -1);
    std::fill(frameDirty.begin(), frameDirty.end(), false);
    resetFreeFrames();
    resetMetrics("FIFO");
}

AccessResult FIFOReplacement::access(PageNumber page, AccessType type) {
    ++metrics.totalReferences;
    AccessResult res; res.page = page; res.type = type;
    auto it = pageMap.find(page);
    if (it != pageMap.end()) {
        ++metrics.pageHits;
        res.hit = true;
        res.allocatedFrame = it->second->data.frame;
        if (type == AccessType::WRITE) {
            it->second->data.dirty = true;
            frameDirty[res.allocatedFrame] = true;
        }
    } else {
        ++metrics.pageFaults;
        res.pageFault = true;
        FrameNumber target = 0;
        if (hasFreeFrame()) {
            target = takeFreeFrame();
        } else {
            auto* victimNode = arrivalList.getHead(); // O(1): page loaded earliest
            Entry victim = victimNode->data;
            res.victimEvicted = true; res.victimPage = victim.page;
            target = victim.frame;
            ++metrics.evictions;
            if (victim.dirty || frameDirty[target]) {
                res.dirtyWriteback = true;
                ++metrics.dirtyWritebacks;
            }
            pageMap.erase(victim.page);
            arrivalList.pop_front();
        }
        bool isDirty = (type == AccessType::WRITE);
        auto* newNode = arrivalList.push_back({page, target, isDirty});
        pageMap[page] = newNode;
        frames[target] = static_cast<int>(page);
        frameDirty[target] = isDirty;
        res.allocatedFrame = target;
    }
    if (recordFrames) res.currentFrames = frames;
    return res;
}

// -------------------------------------------------------------
// LIFO Implementation (O(1) DLL used as a stack)
// -------------------------------------------------------------
LIFOReplacement::LIFOReplacement(size_t frameCount)
    : PageReplacementAlgorithm(frameCount, "LIFO"),
      frames(frameCount, -1),
      frameDirty(frameCount, false) {}

void LIFOReplacement::reset() {
    loadStack.clear();
    pageMap.clear();
    std::fill(frames.begin(), frames.end(), -1);
    std::fill(frameDirty.begin(), frameDirty.end(), false);
    resetFreeFrames();
    resetMetrics("LIFO");
}

AccessResult LIFOReplacement::access(PageNumber page, AccessType type) {
    ++metrics.totalReferences;
    AccessResult res; res.page = page; res.type = type;
    auto it = pageMap.find(page);
    if (it != pageMap.end()) {
        // Hit: LIFO only cares about load order, so nothing moves
        ++metrics.pageHits;
        res.hit = true;
        res.allocatedFrame = it->second->data.frame;
        if (type == AccessType::WRITE) {
            it->second->data.dirty = true;
            frameDirty[res.allocatedFrame] = true;
        }
    } else {
        ++metrics.pageFaults;
        res.pageFault = true;
        FrameNumber target = 0;
        if (hasFreeFrame()) {
            target = takeFreeFrame();
        } else {
            auto* victimNode = loadStack.getTail(); // O(1): most recently loaded page (top of stack)
            Entry victim = victimNode->data;
            res.victimEvicted = true; res.victimPage = victim.page;
            target = victim.frame;
            ++metrics.evictions;
            if (victim.dirty || frameDirty[target]) {
                res.dirtyWriteback = true;
                ++metrics.dirtyWritebacks;
            }
            pageMap.erase(victim.page);
            loadStack.pop_back();
        }
        bool isDirty = (type == AccessType::WRITE);
        auto* newNode = loadStack.push_back({page, target, isDirty}); // push onto stack
        pageMap[page] = newNode;
        frames[target] = static_cast<int>(page);
        frameDirty[target] = isDirty;
        res.allocatedFrame = target;
    }
    if (recordFrames) res.currentFrames = frames;
    return res;
}

// -------------------------------------------------------------
// LRU Implementation (O(1) DLL + Hash Map)
// -------------------------------------------------------------
LRUReplacement::LRUReplacement(size_t frameCount)
    : PageReplacementAlgorithm(frameCount, "LRU"),
      frames(frameCount, -1),
      frameDirty(frameCount, false) {}

void LRUReplacement::reset() {
    lruList.clear();
    pageMap.clear();
    std::fill(frames.begin(), frames.end(), -1);
    std::fill(frameDirty.begin(), frameDirty.end(), false);
    resetFreeFrames();
    resetMetrics("LRU");
}

AccessResult LRUReplacement::access(PageNumber page, AccessType type) {
    ++metrics.totalReferences;
    AccessResult res; res.page = page; res.type = type;
    auto it = pageMap.find(page);
    if (it != pageMap.end()) {
        ++metrics.pageHits;
        res.hit = true;
        auto* node = it->second;
        lruList.move_to_front(node); // O(1) promotion
        FrameNumber frame = node->data.frame;
        res.allocatedFrame = frame;
        if (type == AccessType::WRITE) {
            node->data.dirty = true;
            frameDirty[frame] = true;
        }
    } else {
        ++metrics.pageFaults;
        res.pageFault = true;
        FrameNumber target = 0;
        if (hasFreeFrame()) {
            target = takeFreeFrame();
        } else {
            auto* victimNode = lruList.getTail(); // O(1) LRU victim
            Entry victim = victimNode->data;
            res.victimEvicted = true; res.victimPage = victim.page;
            target = victim.frame;
            ++metrics.evictions;
            if (victim.dirty || frameDirty[target]) {
                res.dirtyWriteback = true;
                ++metrics.dirtyWritebacks;
            }
            pageMap.erase(victim.page);
            lruList.pop_back();
        }
        bool isDirty = (type == AccessType::WRITE);
        auto* newNode = lruList.push_front({page, target, isDirty});
        pageMap[page] = newNode;
        frames[target] = static_cast<int>(page);
        frameDirty[target] = isDirty;
        res.allocatedFrame = target;
    }
    if (recordFrames) res.currentFrames = frames;
    return res;
}

// -------------------------------------------------------------
// LFU Implementation (O(1) Frequency Buckets)
// -------------------------------------------------------------
LFUReplacement::LFUReplacement(size_t frameCount)
    : PageReplacementAlgorithm(frameCount, "LFU"),
      minFreq(0),
      frames(frameCount, -1),
      frameDirty(frameCount, false) {}

void LFUReplacement::reset() {
    pageMap.clear();
    freqBuckets.clear();
    minFreq = 0;
    std::fill(frames.begin(), frames.end(), -1);
    std::fill(frameDirty.begin(), frameDirty.end(), false);
    resetFreeFrames();
    resetMetrics("LFU");
}

AccessResult LFUReplacement::access(PageNumber page, AccessType type) {
    ++metrics.totalReferences;
    AccessResult res; res.page = page; res.type = type;
    auto it = pageMap.find(page);
    if (it != pageMap.end()) {
        ++metrics.pageHits;
        res.hit = true;
        PageNode node = it->second;
        uint32_t oldFreq = node->data.freq;
        res.allocatedFrame = node->data.frame;
        if (type == AccessType::WRITE) {
            node->data.dirty = true;
            frameDirty[node->data.frame] = true;
        }
        // Move the same node to the next bucket: O(1), no new allocation
        auto bucketIt = freqBuckets.find(oldFreq);
        bucketIt->second.detach(node);
        if (bucketIt->second.empty()) {
            freqBuckets.erase(bucketIt);
            if (minFreq == oldFreq) minFreq = oldFreq + 1;
        }
        node->data.freq = oldFreq + 1;
        freqBuckets[oldFreq + 1].attach_front(node); // head = newest in this bucket
    } else {
        ++metrics.pageFaults;
        res.pageFault = true;
        FrameNumber target = 0;
        if (hasFreeFrame()) {
            target = takeFreeFrame();
        } else {
            auto& bucket = freqBuckets[minFreq];
            auto* victimNode = bucket.getTail(); // fewest uses; tie -> reached that count first
            Entry victim = victimNode->data;
            res.victimEvicted = true; res.victimPage = victim.page;
            target = victim.frame;
            ++metrics.evictions;
            if (victim.dirty || frameDirty[target]) {
                res.dirtyWriteback = true;
                ++metrics.dirtyWritebacks;
            }
            pageMap.erase(victim.page);
            bucket.pop_back();
            if (bucket.empty()) freqBuckets.erase(minFreq);
        }
        bool isDirty = (type == AccessType::WRITE);
        minFreq = 1; // a new page always has count 1, the smallest possible
        pageMap[page] = freqBuckets[1].push_front({page, target, 1, isDirty});
        frames[target] = static_cast<int>(page);
        frameDirty[target] = isDirty;
        res.allocatedFrame = target;
    }
    if (recordFrames) res.currentFrames = frames;
    return res;
}

// -------------------------------------------------------------
// MFU Implementation (O(F) scan; a baseline, rarely good in practice)
// -------------------------------------------------------------
MFUReplacement::MFUReplacement(size_t frameCount)
    : PageReplacementAlgorithm(frameCount, "MFU"),
      frames(frameCount, -1),
      frameDirty(frameCount, false),
      timer(0) {}

void MFUReplacement::reset() {
    resident.clear();
    std::fill(frames.begin(), frames.end(), -1);
    std::fill(frameDirty.begin(), frameDirty.end(), false);
    timer = 0;
    resetFreeFrames();
    resetMetrics("MFU");
}

AccessResult MFUReplacement::access(PageNumber page, AccessType type) {
    ++metrics.totalReferences;
    ++timer;
    AccessResult res; res.page = page; res.type = type;
    auto it = resident.find(page);
    if (it != resident.end()) {
        ++metrics.pageHits;
        res.hit = true;
        it->second.freq++;
        it->second.lastUsed = timer;
        res.allocatedFrame = it->second.frame;
        if (type == AccessType::WRITE) {
            it->second.dirty = true;
            frameDirty[res.allocatedFrame] = true;
        }
    } else {
        ++metrics.pageFaults;
        res.pageFault = true;
        FrameNumber target = 0;
        if (hasFreeFrame()) {
            target = takeFreeFrame();
        } else {
            // Most uses; tie -> least recently used
            PageNumber victimPage = 0;
            uint32_t maxFreq = 0;
            uint64_t oldest = std::numeric_limits<uint64_t>::max();
            for (const auto& kv : resident) {
                if (kv.second.freq > maxFreq || (kv.second.freq == maxFreq && kv.second.lastUsed < oldest)) {
                    maxFreq = kv.second.freq;
                    oldest = kv.second.lastUsed;
                    victimPage = kv.first;
                }
            }
            Entry victim = resident[victimPage];
            res.victimEvicted = true; res.victimPage = victim.page;
            target = victim.frame;
            ++metrics.evictions;
            if (victim.dirty || frameDirty[target]) {
                res.dirtyWriteback = true;
                ++metrics.dirtyWritebacks;
            }
            resident.erase(victimPage);
        }
        bool isDirty = (type == AccessType::WRITE);
        resident[page] = {page, target, 1, timer, isDirty};
        frames[target] = static_cast<int>(page);
        frameDirty[target] = isDirty;
        res.allocatedFrame = target;
    }
    if (recordFrames) res.currentFrames = frames;
    return res;
}

// -------------------------------------------------------------
// Optimal Implementation
// -------------------------------------------------------------
constexpr size_t OptimalReplacement::NEVER;

OptimalReplacement::OptimalReplacement(size_t frameCount)
    : PageReplacementAlgorithm(frameCount, "Optimal (OPT)"),
      frames(frameCount, -1),
      frameDirty(frameCount, false) {}

void OptimalReplacement::reset() {
    resident.clear();
    nextUseOf.clear();
    std::fill(frames.begin(), frames.end(), -1);
    std::fill(frameDirty.begin(), frameDirty.end(), false);
    resetFreeFrames();
    resetMetrics("Optimal (OPT)");
}

// One backward pass: remember where each page was last seen (from the right)
void OptimalReplacement::setFutureReferences(const std::vector<MemoryReference>& refs) {
    PageReplacementAlgorithm::setFutureReferences(refs);
    nextUseAt.assign(refs.size(), NEVER);
    std::unordered_map<PageNumber, size_t> seenAt;
    for (size_t i = refs.size(); i > 0; --i) {
        size_t idx = i - 1;
        auto it = seenAt.find(refs[idx].page);
        nextUseAt[idx] = (it != seenAt.end()) ? it->second : NEVER;
        seenAt[refs[idx].page] = idx;
    }
}

size_t OptimalReplacement::findNextUse(PageNumber page, size_t fromIndex) const {
    for (size_t i = fromIndex; i < futureReferences.size(); ++i) {
        if (futureReferences[i].page == page) return i;
    }
    return NEVER;
}

// Next use of `page` after the current step: O(1) from the table when the
// current access lines up with the future list, otherwise an O(N) scan.
size_t OptimalReplacement::nextUseAfterCurrent(PageNumber page) const {
    if (currentStep < futureReferences.size() && futureReferences[currentStep].page == page) {
        return nextUseAt[currentStep];
    }
    return findNextUse(page, currentStep + 1);
}

AccessResult OptimalReplacement::access(PageNumber page, AccessType type) {
    ++metrics.totalReferences;
    AccessResult res; res.page = page; res.type = type;
    size_t nextUse = nextUseAfterCurrent(page);
    auto it = resident.find(page);
    if (it != resident.end()) {
        ++metrics.pageHits;
        res.hit = true;
        res.allocatedFrame = it->second;
        nextUseOf[page] = nextUse;
        if (type == AccessType::WRITE) frameDirty[res.allocatedFrame] = true;
    } else {
        ++metrics.pageFaults;
        res.pageFault = true;
        FrameNumber target = 0;
        if (hasFreeFrame()) {
            target = takeFreeFrame();
        } else {
            // Farthest next use wins; a page never used again is taken at once.
            // Frames are scanned in order, so ties always go to the lowest frame.
            PageNumber victimPage = static_cast<PageNumber>(frames[0]);
            size_t farthest = 0;
            for (size_t f = 0; f < frameCapacity; ++f) {
                PageNumber candidate = static_cast<PageNumber>(frames[f]);
                size_t candidateNext = nextUseOf[candidate];
                if (candidateNext == NEVER) {
                    victimPage = candidate;
                    break;
                }
                if (candidateNext > farthest) {
                    farthest = candidateNext;
                    victimPage = candidate;
                }
            }
            target = resident[victimPage];
            res.victimEvicted = true; res.victimPage = victimPage;
            ++metrics.evictions;
            if (frameDirty[target]) {
                res.dirtyWriteback = true;
                ++metrics.dirtyWritebacks;
            }
            resident.erase(victimPage);
            nextUseOf.erase(victimPage);
        }
        bool isDirty = (type == AccessType::WRITE);
        resident[page] = target;
        nextUseOf[page] = nextUse;
        frames[target] = static_cast<int>(page);
        frameDirty[target] = isDirty;
        res.allocatedFrame = target;
    }
    if (recordFrames) res.currentFrames = frames;
    return res;
}

// -------------------------------------------------------------
// Clock (Second Chance) Implementation
// -------------------------------------------------------------
ClockReplacement::ClockReplacement(size_t frameCount)
    : PageReplacementAlgorithm(frameCount, "Clock"),
      frames(frameCount, -1),
      frameDirty(frameCount, false),
      refBit(frameCount, false),
      hand(0) {}

void ClockReplacement::reset() {
    resident.clear();
    std::fill(frames.begin(), frames.end(), -1);
    std::fill(frameDirty.begin(), frameDirty.end(), false);
    std::fill(refBit.begin(), refBit.end(), false);
    hand = 0;
    resetFreeFrames();
    resetMetrics("Clock");
}

AccessResult ClockReplacement::access(PageNumber page, AccessType type) {
    ++metrics.totalReferences;
    AccessResult res; res.page = page; res.type = type;
    auto it = resident.find(page);
    if (it != resident.end()) {
        ++metrics.pageHits;
        res.hit = true;
        res.allocatedFrame = it->second;
        refBit[it->second] = true; // what the hardware does on every access
        if (type == AccessType::WRITE) frameDirty[res.allocatedFrame] = true;
    } else {
        ++metrics.pageFaults;
        res.pageFault = true;
        FrameNumber target = 0;
        if (hasFreeFrame()) {
            target = takeFreeFrame();
        } else {
            // Give every recently used page a second chance: clear its bit and move on.
            // Terminates within two sweeps because the bits are cleared on the way.
            while (refBit[hand]) {
                refBit[hand] = false;
                hand = (hand + 1) % frameCapacity;
            }
            target = static_cast<FrameNumber>(hand);
            PageNumber victimPage = static_cast<PageNumber>(frames[target]);
            res.victimEvicted = true; res.victimPage = victimPage;
            ++metrics.evictions;
            if (frameDirty[target]) {
                res.dirtyWriteback = true;
                ++metrics.dirtyWritebacks;
            }
            resident.erase(victimPage);
            hand = (hand + 1) % frameCapacity; // next sweep starts after the new page
        }
        bool isDirty = (type == AccessType::WRITE);
        resident[page] = target;
        frames[target] = static_cast<int>(page);
        frameDirty[target] = isDirty;
        refBit[target] = true;
        res.allocatedFrame = target;
    }
    if (recordFrames) res.currentFrames = frames;
    return res;
}

} // namespace vmem
