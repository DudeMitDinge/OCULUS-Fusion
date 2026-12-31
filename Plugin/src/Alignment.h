#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace fusion {
// Raw bass onset relative to the KEY, not a reconstruction of another note.
// Store integer microseconds for an exact, small, sample-rate-independent recall.
struct Alignment {
    struct Data {
        int mode=0, count=0, offset=0;
        bool valid=false;
        std::array<int,16> onset{}; // oldest first
    };
    struct View {
        std::atomic<int> mode{0},count{0},offset{0};
        std::atomic<bool> valid{false};
        std::array<std::atomic<int>,16> onset{};
        std::atomic<unsigned> revision{0};
        void publish(const Data& d) noexcept {
            revision.fetch_add(1);
            mode=d.mode; count=d.count; offset=d.offset; valid=d.valid;
            for (size_t i=0;i<16;++i) onset[i]=d.onset[i];
            revision.fetch_add(1);
        }
        // Only used on state transfer. Never wait for the other thread.
        Data snapshot() const noexcept {
            Data result;
            for (int attempt=0;attempt<3;++attempt) {
                unsigned start=revision.load();
                if (start&1) continue;
                result.mode=mode; result.count=count; result.offset=offset; result.valid=valid;
                for (size_t i=0;i<16;++i) result.onset[i]=onset[i];
                if (start==revision.load()) return result;
            }
            return {};
        }
    };
    Data data;
    View display, pending;
    int high=0;
    double target=0, first=0, peak=0;
    bool collecting=false;

    void restore(Data d) noexcept {
        collecting=false;
        data=d;
        display.publish(data);
    }
    void select(int mode) noexcept {
        if (mode==data.mode) return;
        Data next;
        next.mode=mode;
        restore(next);
    }
    void arm(double nominal) noexcept {
        target=nominal;
        collecting=data.mode!=0 && !(data.mode==1 && data.valid);
        high=0;first=0;peak=0;
    }
    void step(double elapsed,double level,double rate) noexcept {
        if (!collecting) return;
        const double t=elapsed-target;
        if (t< -16) return;
        // A continuous or ambiguous bass does not supply a usable onset.
        if (t< -12) {
            if (level>.0032) collecting=false;
            return;
        }
        if (t<=16) {
            if (level>=.01) {
                if (!high) first=t;
                ++high;
            }
            peak=std::max(peak,level);
            return;
        }
        collecting=false;
        if (peak<.03 || first>12 || high<rate*.0006) return;
        if (data.count==16) {
            for (int i=1;i<16;++i) data.onset[i-1]=data.onset[i];
        } else ++data.count;
        data.onset[data.count-1]=int(std::round(1000*first));
        if (data.count==16) {
            auto sorted=data.onset;
            std::sort(sorted.begin(),sorted.end());
            int mid=(sorted[7]+sorted[8])/2;
            int votes=0;
            for (int x:sorted) if (std::abs(x-mid)<=1200) ++votes;
            // Keep the last reliable adaptive offset through inconclusive runs.
            if (votes>=12) {data.valid=true;data.offset=mid;}
        }
        display.publish(data);
    }
    double offset() const noexcept {return data.valid ? data.offset*.001 : 0.;}
};
} // namespace fusion
