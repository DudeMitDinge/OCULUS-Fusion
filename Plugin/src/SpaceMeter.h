#pragma once
#include "Overlap.h"
#include <memory>

namespace fusion {
// Producer is the audio callback, consumer is the editor. Each packet covers
// 64 input samples and a snapshot of the two possible SPACE signal paths.
// The DSP never waits for a paint, even if the host suspends the editor.
class SpaceMeter {
public:
    static constexpr int chunk=64, slots=1024;
    struct Bank {
        double low=0,high=0;
        std::array<float,16> depth{};
        void take(const Overlap& path,double factor) noexcept {
            low=high=0;
            if (factor<=0 || path.space<=0) return;
            double sum=0;
            for (const auto& cell:path.cells) sum+=cell.weight;
            if (sum<=1.e-12) return;
            low=path.setting.low;high=path.setting.high;
            const double scale=factor*path.space/sum;
            for (size_t i=0;i<depth.size();++i) depth[i]=float(scale*path.cells[i].weight);
        }
    };
    struct Cut {
        Bank now,prior;
        double rate=0;
        int serial=0;
        bool active() const {return now.low>0 || prior.low>0;}
    };
    struct Packet {
        std::array<std::array<float,4>,chunk> wave;
        Cut cut;
        int revision=0;
    };
    std::atomic<bool> watching{false};
    void reset() noexcept {fill=0;}
    bool push(Stereo x,Stereo k) noexcept {
        buffer[write].wave[fill++]={float(x[0]),float(x[1]),float(k[0]),float(k[1])};
        if (fill!=chunk) return false;
        fill=0;return true;
    }
    void publish(double rate,int serial,int rev,const Overlap& now,const Overlap& prior,
                 double factor,double blend) noexcept {
        const int next=(write+1)%slots;
        if (next==readIndex.load(std::memory_order_acquire)) {
            dropped.store(true,std::memory_order_release);return;
        }
        auto& dst=buffer[write];
        dst.revision=rev;
        dst.cut.serial=serial;
        dst.cut.rate=rate;
        dst.cut.now.take(now,factor);
        dst.cut.prior.take(prior,factor*blend);
        write=next;end.store(next,std::memory_order_release);
    }
    template<typename Read> bool collect(Read&& consume) noexcept {
        const int stop=end.load(std::memory_order_acquire);
        int start=readIndex.load(std::memory_order_relaxed);
        const bool ok=!dropped.exchange(false,std::memory_order_acq_rel);
        if (ok) while (start!=stop) {
            consume(buffer[start]);
            start=(start+1)%slots;
        }
        readIndex.store(stop,std::memory_order_release);
        return ok;
    }
private:
    std::unique_ptr<Packet[]> buffer=std::make_unique<Packet[]>(slots);
    std::atomic<int> readIndex{0},end{0};
    std::atomic<bool> dropped{false};
    int fill=0,write=0;
};
} // namespace fusion
