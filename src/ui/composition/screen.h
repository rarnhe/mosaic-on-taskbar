#pragma once
#include "track.h"
#include "normal.h"
#include "mosaic.h"
#include "../taskbar/band.h"

namespace taskbar_visual {
class Screen {
    NormalRow title,message;
    MosaicVisual dots;
    Track first,second,mosaicTrack;
    std::shared_ptr<const NormalRaster> oldTitle,oldMessage;
    comp::CompositionSpriteShape oldDots{nullptr};
    bool row(NormalRow& view,Track& track,std::shared_ptr<const NormalRaster>& old,
             layout::Box flow,bool up,double offset,double capacity,Clock::time_point epoch) {
        auto data=view.data();
        if (!data) {track.hide();old.reset();return true;}
        if (old!=data) {track.bind(view.element(),view.copy());old=data;}
        const auto length=data->plan.length(up);
        return track.draw(layout::flow(flow,up),up,offset,capacity,length,motion::Loop::text(length),epoch);
    }
public:
    explicit Screen(comp::ContainerVisual const& root)
        :title(root.Compositor()),message(root.Compositor()),dots(root.Compositor()),
         first(root),second(root),mosaicTrack(root) {}
    void hide() {first.hide();second.hide();mosaicTrack.hide();}
    Track const& titleTrack() const {return first;}
    Track const& messageTrack() const {return second;}
    Track const& dotTrack() const {return mosaicTrack;}
    auto titleData() const {return title.data();}
    auto dotIdentity() const {return dots.identity();}
    bool draw(taskbar::Slice const& slice,taskbar::Plan const& plan,taskbar_ipc::Display const& value,
              bool light,Clock::time_point epoch) {
        auto area=slice.area;
        auto box=layout::flow(area.box(),area.vertical);
        const bool up=area.vertical;
        if (value.mode==taskbar_ipc::Mode::mosaic) {
            first.hide();second.hide();
            const unsigned rows=area.rows(),count=area.columns();
            if (!rows || !count || !dots.configure(value.title,rows,area.scale,up,plan.squareDots())) {
                mosaicTrack.hide();return false;
            }
            if (oldDots!=dots.identity()) {mosaicTrack.bind(dots.element(),dots.copy());oldDots=dots.identity();}
            const double thickness=mosaic::extent(rows)/area.scale;
            box.y+=std::floor((std::floor(box.height*area.scale+1e-6)-mosaic::extent(rows))/2)/area.scale;
            box.height=thickness;box.width=mosaic::extent(count)/area.scale;
            const auto offset=plan.dotOffset(slice)*mosaic::pitch/area.scale;
            const auto total=plan.squareDots()?plan.cells*(rows+1)*mosaic::pitch/area.scale:
                mosaic::extent(plan.columns)/area.scale;
            const auto length=mosaic::extent(static_cast<unsigned>(dots.columns()-1))/area.scale;
            auto loop=motion::Loop::dots(dots.period(),static_cast<int32_t>(dots.columns()));
            if (plan.squareDots()) loop.seconds=double(dots.columns()/(rows+1))*(plan.rows+1)*0.1;
            return mosaicTrack.draw(layout::flow(box,up),up,offset,total,
                plan.squareDots()?dots.period():length,loop,epoch);
        }
        mosaicTrack.hide();
        if (value.mode!=taskbar_ipc::Mode::normal && value.mode!=taskbar_ipc::Mode::nativeText) {
            first.hide();second.hide();return false;
        }
        title.configure(value.title,true,light,up,plan.mixedAxes);
        message.configure(value.message,false,light,up,plan.mixedAxes);
        const auto a=up?title.width():title.height(),b=up?message.width():message.height();
        if (a+b>box.height || a+b<=0) {first.hide();second.hide();return false;}
        box.y+=(box.height-a-b)/2;
        box.height=a;
        const bool one=row(title,first,oldTitle,box,up,slice.offset,plan.length,epoch);
        box.y+=a;box.height=b;
        const bool two=row(message,second,oldMessage,box,up,slice.offset,plan.length,epoch);
        return one && two;
    }
};
}
