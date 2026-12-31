#pragma once
#include "ClockPlan.h"
#include <atomic>
#include <memory>

namespace fusion {
struct Trace {
    struct Frame {float key,dry,wet,gain,phase,space,cross;};
    // Mono inputs to the display-only sub analysis. The neutral path already
    // includes DUCK, SPACE, retrigger blending and bypass, but no PHASE.
    struct Sub {float key,before,after,overlap;};
    static constexpr int columns=2400;
    std::array<Frame,columns> data{};
    std::array<Sub,columns> sub{};
    int strategy=0;
    bool spaceOn=false;
    double duration=0,sampleMs=0;
    ClockPlan plan;
    int count=0,revision=-1,verdict=0,confirmations=0;
    double detected=-1,first=-1,last=-1,applied=0;
    bool held=false;
    int serial=-1;
    double stepMs=0;
};

// Triple buffer, single DSP writer and one reader. A frozen display never
// gives up its slot. All trace data, including timing, belong to one hit.
class TraceBuffer {
    static_assert(std::atomic<int>::is_always_lock_free);
    std::array<Trace,3> traces{};
    std::atomic<int> queued{1};
    int writer=0,reader=2,sample=0;
    double ms=0,step=0,increment=0,limit=0;
    bool recording=false;
public:
    void clear() noexcept {recording=false;}
    void publish() noexcept {
        writer=queued.exchange(writer|4,std::memory_order_acq_rel)&3;
        recording=false;
    }
    bool finish() noexcept {
        if (!recording || !sample) return false;
        traces[writer].duration=sample*ms;
        publish();
        return true;
    }
    void arm(const ClockPlan& plan,double rate,int serial,int revision,double duration,
             int strategy=0,bool spaceOn=false) noexcept {
        finish();
        if (duration<=0) return;
        auto& dst=traces[writer];
        dst.plan=plan;dst.count=dst.verdict=dst.confirmations=0;
        dst.detected=dst.first=dst.last=-1;
        dst.held=false;dst.applied=0;
        dst.revision=revision;dst.serial=serial;
        ms=1000./rate;
        step=duration/ms/Trace::columns;
        limit=step*Trace::columns;
        step=std::max(1.,step);
        increment=1./step;
        dst.strategy=strategy;
        dst.spaceOn=spaceOn;
        dst.stepMs=ms*step;dst.sampleMs=ms;
        sample=0;recording=true;
    }
    bool push(Trace::Frame f,int verdict,bool sustain,int count,const Trace::Sub* mono=nullptr) noexcept {
        if (!recording) return false;
        auto& dst=traces[writer];
        if (verdict && !dst.verdict) {dst.detected=sample*ms;dst.verdict=verdict;dst.confirmations=count;}
        if (f.phase>0) {
            if (dst.first<0) dst.first=sample*ms;
            dst.last=sample*ms;
            dst.applied+=ms;
            dst.held|=sustain;
        }
        // Keep the peak of the actual post-gain difference and input
        // overlap in each pixel bin, even for a sub-bin correction.
        if (sample>=dst.count*step && dst.count<Trace::columns) dst.data[dst.count++]=f;
        else {
            auto& prev=dst.data[dst.count-1];
            prev.phase=std::max(prev.phase,f.phase);
            prev.space=std::max(prev.space,f.space);
            if (std::abs(f.cross)>std::abs(prev.cross)) prev.cross=f.cross;
        }
        if (mono) {
            // Scatter the full-rate signal onto the scope grid with a centred
            // triangle (sinc² rejection at aliases). No per-hit array clear.
            const int index=dst.count-1;
            const float right=float((sample-index*step)*increment*increment);
            const float left=float(increment)-right;
            if (!sample) dst.sub[0]={};
            auto& at=dst.sub[index];
            at.key+=left*mono->key;
            at.before+=left*mono->before;
            at.after+=left*mono->after;
            at.overlap+=mono->overlap;
            if (index+1<Trace::columns) {
                auto& next=dst.sub[index+1];
                if (sample==0 || sample-1<index*step) next={};
                next.key+=right*mono->key;
                next.before+=right*mono->before;
                next.after+=right*mono->after;
            }
        }
        ++sample;
        return sample>=limit && finish();
    }
    const Trace& read() noexcept {
        if (queued.load(std::memory_order_acquire)&4)
            reader=queued.exchange(reader,std::memory_order_acq_rel)&3;
        return traces[reader];
    }
};
// PHASE and SPACE always publish at their own deadline. A different DUCK
// period gets a separate trace. A retrigger closes it where it actually ends.
class Scope {
public:
    static constexpr int capacity=8;
private:
    // Each lane owns its own front, pending and back buffers. The writer
    // can lap a stalled UI without reusing its front or dropping a new hit.
    using Bank=std::array<TraceBuffer,capacity>;
    std::unique_ptr<Bank> beats=std::make_unique<Bank>();
    std::atomic<int> latest{-1},floor{0};
    int active=-1;
    TraceBuffer& lane(int serial) noexcept {return (*beats)[serial%capacity];}
    void complete() noexcept {
        latest.store(active,std::memory_order_release);
        active=-1;
    }
    std::unique_ptr<TraceBuffer> period=std::make_unique<TraceBuffer>();
    bool split=false;
public:
    std::atomic<int> hits{0},resets{0};
    std::atomic<float> reduction{0},tempo{207},bar{4};
    void discardHistory() noexcept {floor.store(hits.load(std::memory_order_relaxed),std::memory_order_release);}
    void clear(bool keepCompleted=false) noexcept {
        if (!keepCompleted) discardHistory();
        if (active>=0) lane(active).clear();
        active=-1;
        period->clear();split=false;
        resets.fetch_add(1,std::memory_order_relaxed);
    }
    void arm(const ClockPlan& plan,double rate,int strategy=0,bool spaceOn=false) noexcept {
        if (active>=0 && lane(active).finish()) complete();
        const auto serial=hits.fetch_add(1,std::memory_order_relaxed);
        const auto rev=resets.load(std::memory_order_relaxed);
        split=std::abs(plan.span()-plan.period)>.0001;
        active=serial;
        lane(active).arm(plan,rate,serial,rev,plan.span(),strategy,spaceOn);
        period->arm(plan,rate,serial,rev,split?plan.period:0.);
    }
    void push(Trace::Frame f,int verdict,bool sustain,int count,const Trace::Sub& mono) noexcept {
        if (active>=0 && lane(active).push(f,verdict,sustain,count,&mono)) complete();
        if (split) period->push(f,verdict,sustain,count);
    }
    // All reads run on the same consumer thread. A negative serial denotes
    // an empty view. Published hits are immutable until the next lane read.
    int lastSerial() const noexcept {return latest.load(std::memory_order_acquire);}
    int firstSerial() const noexcept {return floor.load(std::memory_order_acquire);}
    const Trace& at(int id) noexcept {return lane(id).read();}
    const Trace& read() noexcept {return at(std::max(0,lastSerial()));}
    const Trace& readDuck() noexcept {
        const auto& a=read();
        const auto& b=period->read();
        if (b.count>0 && (b.serial>a.serial || (b.serial==a.serial && b.revision>=a.revision))) return b;
        return a;
    }
};
} // namespace fusion
