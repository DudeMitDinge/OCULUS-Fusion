#pragma once
#include "Plugin.h"
#include "Profile.h"
#if JUCE_MAC
 #include "CurveNumbers.h"
#else
 #include <charconv>
#endif
#include <optional>

namespace fusion::ui {
using namespace juce;
// Only formats 2–4 embedded DUCK controls in a curve. Keep these out
// of the shape, even in memory. Loading them is an explicit legacy action.
struct CurveRate {
    static constexpr int freeMode=5;
    static constexpr const char* names[]{"1/16","1/8","1/4","1/2","1 Bar","Free"};
    int mode=-1,hundredths=-1;
    bool operator==(const CurveRate&) const=default;
    bool valid() const {
        return mode>=0 && mode<=freeMode && (mode==freeMode?
            hundredths>=1000 && hundredths<=800000 : hundredths==-1);
    }
    double milliseconds() const {return hundredths*.01;}
    String caption() const {
        if (mode<0) return "Ohne Rate";
        return mode==freeMode?"Free  "+String(milliseconds(),2).replaceCharacter('.',',')+" ms":String(names[mode]);
    }
};

// Normalized knot parameters belong to the shape only when actually linked.
struct CurveEdit {
    Drawing d;
    // Empty for shapes. A full preset includes every sound parameter.
    // Undo snapshots retain only the individual controls that changed.
    std::array<std::optional<float>,Count> params{};
    std::array<float,10> levels{};
    int index=0;
    static bool setting(int i) {return i!=Bypass && (i<Knot || i>=Align);}
    bool same(const CurveEdit& b) const {return d==b.d && levels==b.levels && params==b.params;}
    float value(const Plugin& fx,int id) const {
        return params[id]?fx.controls[id]->convertFrom0to1(*params[id]):fx.value(id);
    }
    ClockPlan preview(const Plugin& fx) const {
        auto plan=fx.preview();
        if (params[DuckRate]) {
            const double manual=value(fx,Offset);
            const auto offset=value(fx,Align)==fx.value(Align)?fx.displayedOffset(manual):manual;
            plan.setDuckTiming(roundToInt(value(fx,DuckRate)),std::round(100.*value(fx,DuckMs))*.01,
                               offset,value(fx,Attack));
        }
        return plan;
    }
    double level(int i) const {auto a=d.point[i];return a.source<0?a.level:levels[a.source];}
    bool uses(int j) const {
        for (int i=0;i<d.count;++i)
            if (d.point[i].source==j || d.point[i].profile==DuckPoint::reference) return true;
        return false;
    }
    CurveEdit placedOn(const CurveEdit& current) const {
        CurveEdit copy=*this;
        if (!params[Fusion])
            for (int j=0;j<10;++j) if (!uses(j)) copy.levels[j]=current.levels[j];
        copy.index=d.count>2?1:0;
        for (int i=1;i<d.count-1;++i) if (d.point[i].source==0) copy.index=i;
        return copy;
    }
};

// The editor owns the library. The processor reads just the separate
// default preset at construction, without scanning these directories.
class CurveStore {
public:
    struct Entry {
        String name;
        CurveEdit edit;
        File file;
        String contents;
        CurveRate timing;
        std::optional<float> fade,offset,depth;
        CurveEdit withValues(const Plugin& fx) const {
            auto result=edit;
            if (timing.valid()) {
                result.params[DuckRate]=fx.controls[DuckRate]->convertTo0to1(float(timing.mode));
                if (timing.mode==CurveRate::freeMode)
                    result.params[DuckMs]=fx.controls[DuckMs]->convertTo0to1(float(timing.milliseconds()));
                result.params[Attack]=fade;result.params[Offset]=offset;result.params[Depth]=depth;
            }
            return result;
        }
    };
    // A parameter schema is required for a preset. Plain curves have none.
    const Plugin* schema;
    String extension;
    File directory;
    explicit CurveStore(const Plugin* host=nullptr) : schema(host),
        extension(host?".fusionpreset":".fusioncurve"),
        directory(profileDirectory().getChildFile(host?"Presets":"Kurven")) {}
    std::vector<Entry> list;
    int skipped=0;
    static constexpr int maxName=32;
    static bool validName(const String& name) {
        if (name.isEmpty() || name.length()>maxName || name!=name.trim()) return false;
        for (auto c:name) if (c<32 || c==127) return false;
        return true;
    }
    // Decimal strings with a lossless round trip, including tiny bends and
    // positions very close to a time marker. JSON decimal rounding can move
    // these by one or more representable values.
    static String decimal(double x) {
       #if JUCE_MAC
        return String::fromUTF8(curve_numbers::decimal(x).c_str());
       #else
        char buf[64];
        const auto out=std::to_chars(buf,buf+sizeof(buf),x,std::chars_format::general);
        return String::fromUTF8(buf,int(out.ptr-buf));
       #endif
    }
    static bool number(const var& v,double& result) {
        if (!v.isString()) return false;
        const auto s=v.toString();
        const auto* start=s.toRawUTF8();
        const auto* end=start+s.getNumBytesAsUTF8();
       #if JUCE_MAC
        return curve_numbers::number(start,end,result);
       #else
        const auto parsed=std::from_chars(start,end,result,std::chars_format::general);
        return parsed.ec==std::errc{} && parsed.ptr==end && std::isfinite(result);
       #endif
    }
    static bool normalized(const var& data,std::optional<float>& value) {
        double x;
        if (!number(data,x) || x<0 || x>1) return false;
        value=float(x);
        return true;
    }
    static String encode(const String& name,const CurveEdit& s,const Plugin* host=nullptr) {
        auto* record=new DynamicObject;
        var root(record);
        record->setProperty("name",name);
        if (host) {
            record->setProperty("format","oculus.fusion.preset.1");
            auto* values=new DynamicObject;
            record->setProperty("parameters",var(values));
            for (int i=0;i<Count;++i) if (CurveEdit::setting(i)) {
                if (!s.params[i]) return {};
                // Keep standard-range presets byte compatible with earlier readers.
                if (i>=CentreTrim && *s.params[i]==host->controls[i]->getDefaultValue()) continue;
                values->setProperty(host->controls[i]->paramID,decimal(*s.params[i]));
            }
        } else {
            // The original interchange format stores only the drawing.
            record->setProperty("format","oculus.fusion.curve.1");
        }
        Array<var> values,points;
        for (int i=0;i<10;++i) values.add(host || s.uses(i)?var(decimal(s.levels[i])):var());
        for (int i=0;i<s.d.count;++i) {
            const auto& p=s.d.point[i];
            Array<var> data{decimal(p.key),decimal(p.level),decimal(p.bend),p.source,p.smooth,p.profile};
            points.add(var(data));
        }
        record->setProperty("levels",var(values));record->setProperty("points",var(points));
        return JSON::toString(root,true,17);
    }
    static bool decodeLegacy(const var& data,Entry& next) {
        const auto format=data["format"].toString();
        const bool withDepth=format=="oculus.fusion.curve.4";
        if (withDepth) {
            if (!normalized(data["depthNormalized"],next.depth)) return false;
        } else if (data.hasProperty("depthNormalized")) return false;
        const bool withControls=withDepth || format=="oculus.fusion.curve.3";
        if (withControls) {
            if (!normalized(data["fadeNormalized"],next.fade) ||
                !normalized(data["b1OffsetNormalized"],next.offset)) return false;
        } else if (data.hasProperty("fadeNormalized") || data.hasProperty("b1OffsetNormalized")) return false;
        if (withControls || format=="oculus.fusion.curve.2") {
            if (!data["rate"].isString()) return false;
            for (int i=0;i<=CurveRate::freeMode;++i)
                if (data["rate"].toString()==CurveRate::names[i]) next.timing.mode=i;
            if (next.timing.mode==CurveRate::freeMode) {
                const auto& time=data["freeMs"];
                if (!(time.isInt() || time.isDouble())) return false;
                const double t=double(time);
                if (!std::isfinite(t) || t<10. || t>8000.) return false;
                next.timing.hundredths=roundToInt(t*100.);
                if (std::abs(t-next.timing.milliseconds())>1.e-7) return false;
            } else if (data.hasProperty("freeMs")) return false;
            if (!next.timing.valid()) return false;
        } else if (format!="oculus.fusion.curve.1" || data.hasProperty("rate") || data.hasProperty("freeMs")) return false;
        return true;
    }
    static bool decode(Entry& e,const Plugin* host=nullptr) {
        const auto data=JSON::parse(e.contents);
        if (!data.isObject() || !data["format"].isString() ||
            !data["name"].isString() || !validName(data["name"].toString())) return false;
        auto* points=data["points"].getArray();auto* levels=data["levels"].getArray();
        if (!points || !levels || levels->size()!=10 || points->size()<2 || points->size()>Drawing::limit) return false;
        CurveEdit next;
        e.timing={};e.fade.reset();e.offset.reset();e.depth.reset();
        if (host) {
            auto* values=data["parameters"].getDynamicObject();
            if (data["format"].toString()!="oculus.fusion.preset.1" || !values) return false;
            int n=0;
            for (int i=0;i<Count;++i) if (CurveEdit::setting(i)) {
                auto* p=host->controls[i];
                if (i>=CentreTrim && !values->hasProperty(p->paramID)) {
                    next.params[i]=p->getDefaultValue();
                    continue;
                }
                if (!normalized(values->getProperty(p->paramID),next.params[i])) return false;
                const auto x=*next.params[i];
                if (p->isDiscrete() && std::abs(p->convertTo0to1(p->convertFrom0to1(x))-x)>1.e-6f) return false;
                ++n;
            }
            if (values->getProperties().size()!=n) return false;
        } else if (data.hasProperty("parameters") || !decodeLegacy(data,e)) return false;
        next.d.count=0;
        for (const auto& entry:*points) {
            auto* p=entry.getArray();
            if (!p || p->size()!=6) return false;
            const auto& a=*p;
            double x,y,bend;
            if (!number(a[0],x) || !number(a[1],y) || !number(a[2],bend) || !a[3].isInt() ||
                !a[4].isBool() || !a[5].isInt()) return false;
            next.d.point[next.d.count++]={x,y,bend,int(a[3]),bool(a[4]),int(a[5])};
        }
        if (!next.d.valid()) return false;
        for (int i=0;i<10;++i) if (host || next.uses(i)) {
            const auto& v=levels->getReference(i);
            double value;
            if (!number(v,value) || value<0 || value>1) return false;
            next.levels[i]=float(value);
        }
        e.name=data["name"].toString();e.edit=next;
        return true;
    }
    void refresh() {
        list.clear();skipped=0;
        if (!directory.isDirectory()) return;
        for (const auto& path:directory.findChildFiles(File::findFiles,false,"*"+extension)) {
            Entry item;item.file=path;
            if (path.getSize()>65536) {++skipped;continue;}
            item.contents=path.loadFileAsString();
            if (!decode(item,schema)) {++skipped;continue;}
            list.push_back(std::move(item));
        }
        std::sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.name.compareNatural(b.name)<0;});
    }
    int find(const String& name) const {
        for (size_t i=0;i<list.size();++i) if (list[i].name.equalsIgnoreCase(name)) return int(i);
        return -1;
    }
    static bool current(const Entry& item) {
        return item.file.existsAsFile() && item.file.getSize()<=65536 && item.file.loadFileAsString()==item.contents;
    }
    bool write(const String& name,const CurveEdit& snapshot,const Entry* replace) {
        const auto target=replace?replace->file:directory.getChildFile(Uuid().toString()+extension);
        if (target.getParentDirectory()!=directory) return false;
        return store(target,name,snapshot,schema,replace);
    }
    static bool store(const File& target,const String& name,const CurveEdit& snapshot,
                      const Plugin* schema,const Entry* replace) {
        if (!validName(name) || !snapshot.d.valid()) return false;
        const auto text=encode(name,snapshot,schema);
        const auto directory=target.getParentDirectory();
        if (text.isEmpty() || directory.createDirectory().failed()) return false;
        TemporaryFile staged(target);
        auto tmp=staged.getFile();
        if (!tmp.replaceWithText(text,false,false,"\n")) return false;
        Entry check;check.contents=tmp.loadFileAsString();
        if (check.contents!=text || !decode(check,schema) || check.name!=name ||
            !check.edit.placedOn(snapshot).same(snapshot)) return false;
        if (!replace && target.exists()) return false;
        if (replace && (target!=replace->file || !current(*replace) || !replace->name.equalsIgnoreCase(name))) return false;
        if (replace && replace->timing.valid()) {
            // An explicit replacement of an old curve drops its embedded
            // controls. Preserve the exact old file before replacing it.
            const auto folder=directory.getChildFile("Archiv");
            const auto backup=folder.getChildFile(Uuid().toString()+target.getFileExtension());
            if (folder.createDirectory().failed() || !target.copyFileTo(backup) ||
                backup.loadFileAsString()!=replace->contents || !current(*replace)) return false;
        }
        return staged.overwriteTargetFileWithTemporary();
    }
    bool archive(const Entry& item) {
        const auto folder=directory.getChildFile("Archiv");
        return item.file.getParentDirectory()==directory && current(item) && folder.createDirectory().wasOk()
            && item.file.moveFileTo(folder.getChildFile(Uuid().toString()+extension));
    }
};

// A named preset can be archived, renamed or overwritten independently.
// No bypass flag, view preferences, learned history or session state here.
class StartupPreset {
    CurveStore::Entry item;
    int64 bytes=-1;
    Time modified;
public:
    enum class State { factory, personal, invalid };
    State state=State::factory;
    const CurveEdit& edit() const {return item.edit;}
    void read(const Plugin& fx) {
        item={};
        bytes=-1;
        item.file=profileDirectory().getChildFile("Standard.fusionpreset");
        state=State::factory;
        if (!item.file.exists()) return;
        state=State::invalid;
        if (!item.file.existsAsFile()) return;
        bytes=item.file.getSize();
        modified=item.file.getLastModificationTime();
        if (bytes>65536) return;
        item.contents=item.file.loadFileAsString();
        if (CurveStore::decode(item,&fx) && item.name=="Standard") state=State::personal;
    }
    bool save(const Plugin& fx,const CurveEdit& snapshot) const {
        if (state==State::invalid) return false;
        return CurveStore::store(item.file,"Standard",snapshot,&fx,state==State::personal?&item:nullptr);
    }
    bool clear() const {
        if (bytes<0 || !item.file.existsAsFile()) return false;
        // Never load an oversized file. Only clear it if it still matches
        // the size and modification time seen when the picker was opened.
        const bool same=bytes>65536 ? item.file.getSize()==bytes && item.file.getLastModificationTime()==modified
                                    : CurveStore::current(item);
        return same && item.file.deleteFile();
    }
    static void applyToNewInstance(Plugin& fx) {
        StartupPreset preset;
        preset.read(fx);
        if (preset.state!=State::personal) return;
        const auto& s=preset.edit();
        // Construction precedes attachment to the host. Preserve factory
        // parameter defaults and let any following project restore win.
        for (int i=0;i<Count;++i) {
            if (i>=Knot && i<Align) fx.controls[i]->setValue(s.levels[i-Knot]);
            else if (s.params[i]) fx.controls[i]->setValue(*s.params[i]);
        }
        fx.changeDrawing(s.d,false);
    }
};
} // namespace fusion::ui
