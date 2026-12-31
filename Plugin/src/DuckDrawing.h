#pragma once
#include "ClockPlan.h"

namespace fusion {
// Canonical positions between successive real timing landmarks. This keeps
// the measured millisecond offsets on the DNA and the later beat grid on time
// when changing rate, tempo, attack or the learned B1 offset.
struct DuckAxis {
    std::array<double,7> marks;
    explicit DuckAxis(const ClockPlan& p) noexcept : marks{0.,p.duck.attack,
        p.duck.b1-std::min(p.duck.b1*.45,12.),p.duck.b1,
        p.duck.b1+40.*p.duck.scale,p.period*.5,p.period} {}
    double time(double key) const noexcept {
        const int i=std::clamp(int(key),0,5);
        return marks[i]+(marks[i+1]-marks[i])*(key-i);
    }
    double position(double t) const noexcept {
        int i=0;
        while (i<5 && t>marks[i+1]) ++i;
        return i+unit((t-marks[i])/(marks[i+1]-marks[i]));
    }
};
struct DuckPoint {
    double key=0,level=1,bend=0;
    int source=-1;
    bool smooth=false; // Shape of the segment to the right.
    // The starter has one curved return. The original host parameters still
    // drive its reference shape until an explicit edit reshapes that span.
    enum Profile : int { plain, reference, curved };
    int profile=plain;
    bool operator==(const DuckPoint&) const=default;
};
struct Drawing {
    static constexpr int limit=64;
    static constexpr double gap=1.e-7;
    int count=2;
    std::array<DuckPoint,limit> point{};
    Drawing() noexcept {point[1].key=6;}
    static Drawing starter() noexcept {
        Drawing d;
        d.count=6;
        d.point[0].smooth=true;
        d.point[1]={1.,0.};
        d.point[2]={2.,0.,0.,-1,true};
        d.point[3]={3.,1.,0.,0,false,DuckPoint::reference};
        d.point[4]={4.,1.};
        d.point[5]={6.,1.};
        return d;
    }
    static Drawing original() noexcept {
        Drawing d;
        d.count=15;
        d.point[0].smooth=true;
        d.point[1]={1.,0.};
        d.point[2]={2.,0.,0.,-1,true};
        for (int i=0;i<10;++i) d.point[i+3]={3.+times[i]/40.,1.,0.,i};
        d.point[13]={4.,1.};d.point[14]={6.,1.};
        return d;
    }
    bool operator==(const Drawing& b) const noexcept {
        return count==b.count && std::equal(point.begin(),point.begin()+count,b.point.begin());
    }
    bool valid() const noexcept {
        if (count<2 || count>limit || point[0].key!=0 || point[count-1].key!=6) return false;
        int used=0;
        for (int i=0;i<count;++i) {
            const auto& a=point[i];
            if (!std::isfinite(a.key) || !std::isfinite(a.bend) || !std::isfinite(a.level) ||
                std::abs(a.bend)>.96 || a.level<0 || a.level>1 || a.source< -1 || a.source>=10 ||
                (i && a.key-point[i-1].key<gap*.99)) return false;
            if ((i==0 || i==count-1) && (a.level!=1. || a.source!=-1)) return false;
            if (a.profile<DuckPoint::plain || a.profile>DuckPoint::curved ||
                (a.profile && (i==0 || i==count-1 || a.smooth)) ||
                (a.profile==DuckPoint::reference && (a.source!=0 || a.bend!=0 || point[i+1].source!=-1 || point[i+1].level!=1.))) return false;
            if (a.source>=0) {
                if (used&(1<<a.source)) return false;
                used|=1<<a.source;
            }
        }
        return true;
    }
    int add(double x,double value) noexcept {
        if (count>=limit || !(x>0 && x<6)) return -1;
        int i=1;
        while (i<count-1 && point[i].key<x) ++i;
        if (x-point[i-1].key<gap || point[i].key-x<gap) return -1;
        if (point[i-1].profile) point[i-1].profile=DuckPoint::curved;
        for (int j=count;j>i;--j) point[j]=point[j-1];
        point[i]={x,unit(value)};
        ++count;
        return i;
    }
    bool erase(int i) noexcept {
        if (i<=0 || i>=count-1) return false;
        if (point[i-1].profile) point[i-1].profile=DuckPoint::curved;
        for (int j=i;j<count-1;++j) point[j]=point[j+1];
        --count;
        return true;
    }
};

// Prepared once per trigger. The audio thread owns this copy until the
// next trigger. Editing cannot cause a discontinuity in a running envelope.
struct DrawnContour {
    struct Segment {double time,level,bend;bool smooth;int profile;};
    Curve reference{};
    std::array<double,times.size()> referenceMs{};
    std::array<Segment,Drawing::limit> knots{};
    int count=0;
    bool stock=true,originalCorners=true;
    double period=0,attack=0,bridge=0;
    void prepare(const Drawing& drawing,const ClockPlan& p,const Curve& values) noexcept {
        const DuckAxis axis(p);
        period=p.period;attack=axis.marks[1];bridge=axis.marks[2];
        count=drawing.count;
        const auto ref=Drawing::original();
        const auto simple=Drawing::starter();
        reference=values;
        for (int i=1;i+1<count;++i) if (drawing.point[i].profile==DuckPoint::reference) {
            // Evaluate in the original time coordinates. A second conversion
            // via a normalized fraction can change float rounding on a sample.
            const auto x=drawing.point[i].key,y=drawing.point[i+1].key;
            for (size_t j=0;j<times.size();++j)
                referenceMs[j]=axis.time(x+(y-x)*(times[j]/40.));
        }
        stock=drawing==ref || drawing==simple;
        originalCorners=stock || (count>=15 && std::equal(ref.point.begin(),ref.point.begin()+14,drawing.point.begin()))
            || (count>=6 && std::equal(simple.point.begin(),simple.point.begin()+5,drawing.point.begin()));
        for (int i=0;i<count;++i) {
            const auto& a=drawing.point[i];
            knots[i]={axis.time(a.key),a.source<0?a.level:values[a.source],a.bend,a.smooth,a.profile};
        }
    }
    static double blend(const Segment& a,double u) noexcept {
        u=a.smooth?fade(u):unit(u);
        const auto arc=[](double t,double b) {return t*(1.+b)/(1.+b*(2.*t-1.));};
        if (a.profile!=DuckPoint::curved) return arc(u,a.bend);
        // Keep the measured contour at rest. As the user bends the return,
        // blend into a smooth arc through exactly the same handle position.
        const auto centre=(dna[6]-dna[0])/(1.-dna[0]);
        const auto adjusted=2.*arc(centre,a.bend)-1.;
        const auto smooth=arc(u,adjusted);
        const auto weight=std::min(1.,std::abs(a.bend)*5.);
        if (weight>=1.) return smooth;
        const auto measured=unit((recovery(40.*u,1.,dna)-dna[0])/(1.-dna[0]));
        return std::lerp(arc(measured,a.bend),smooth,weight);
    }
    int segment(double t) const noexcept {
        int lo=0,hi=count-1;
        while (hi-lo>1) {
            const int mid=(lo+hi)/2;
            if (t<knots[mid].time) hi=mid; else lo=mid;
        }
        return lo;
    }
    double raw(double t,double initial=1.) const noexcept {
        if (t<0 || t>=period) return 1.;
        const int i=segment(t);
        const auto& a=knots[i];const auto& b=knots[i+1];
        const double left=i==0?initial:a.level;
        const auto u=(t-a.time)/(b.time-a.time);
        if (a.profile==DuckPoint::reference) {
            for (size_t j=0;j<reference.size();++j) if (t<referenceMs[j+1]) {
                const double r=j+1<reference.size()?reference[j+1]:1.;
                return reference[j]+(r-reference[j])*unit((t-referenceMs[j])/(referenceMs[j+1]-referenceMs[j]));
            }
            return 1.;
        }
        return left+(b.level-left)*blend(a,u);
    }
    double gain(const Timing& clock,const Curve& shape,double t,double amount,double initial=1.) const noexcept {
        if (stock) return clock.gain(t,amount,shape,initial);
        const auto base=raw(t,initial);
        if (amount==1. || t<=attack || t>=period) return base;
        const auto pos=clock.position(t);
        if (pos>=58.) return base;
        const double weight=t<bridge ? .5*fade((t-attack)/(bridge-attack)) :
                            pos<=30. ? .5 : .25*(1.+std::cos(pi*(pos-30.)/28.));
        return base*(1.-(1.-amount)*weight);
    }
};
} // namespace fusion
