#ifndef FM_GALLERY_NAVIGATION_H
#define FM_GALLERY_NAVIGATION_H
static inline unsigned fm_gallery_rows(unsigned count){return count/4+(count%4!=0);}
static inline unsigned fm_gallery_cell(unsigned index){return index/4;}
static inline unsigned fm_gallery_entry(unsigned row,unsigned column){return row*4+column;}
static inline int fm_gallery_next(int index,int count,int delta){
    if(index<0||index>=count)return index;
    if((delta==1&&index%4==3)||(delta==-1&&index%4==0))return index;
    int next=index+delta;
    if(next<0)return index;
    if(next>=count)return delta==4&&index/4<(count-1)/4?count-1:index;
    return next;
}
#endif
