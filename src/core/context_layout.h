#ifndef FM_CONTEXT_LAYOUT_H
#define FM_CONTEXT_LAYOUT_H
struct FmContextLayout {float x,y,arrowX,arrowY;};
static inline float fm_context_row_height(unsigned count){return count>7?476.0f/count:60.0f;}
static inline float fm_context_label_point(unsigned count,unsigned length){
 float point=length>34?18.0f:(length>24?22.0f:28.0f);
 const float available=fm_context_row_height(count)-8.0f;
 while(point>16.0f && point+4.0f>available)point-=2.0f;
 return point;
}
static inline FmContextLayout fm_context_layout(float width,float height,float rowY){
 FmContextLayout p={464.0f-width*0.5f,rowY,464.0f-width-12.0f,rowY};
 const float bottom=-252.0f+height*0.5f,top=236.0f-height*0.5f;
 if(p.y<bottom)p.y=bottom;if(p.y>top)p.y=top;
 const float low=p.y-height*0.5f+18.0f,high=p.y+height*0.5f-18.0f;
 if(p.arrowY<low)p.arrowY=low;if(p.arrowY>high)p.arrowY=high;
 return p;
}
#endif
