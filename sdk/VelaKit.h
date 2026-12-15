// Shared touch controls. Safe to include from C. Objective-C clients can
// supply a delegate instead of wiring C function pointers. The platform
// does not need a second UI stack or a resident Objective-C interpreter.
#pragma once
#include "list-view.h"
#include "text-drawing.h"

typedef struct {
  VelaListView view;
  VelaScrollView scroll;
  double downX;
  bool cancelled;
} VelaCollectionView;
static inline void vela_collection_dispose(VelaCollectionView *v) {
  vela_list_dispose(&v->view);
  *v = (VelaCollectionView){0};
}
static inline bool vela_collection_reload(VelaCollectionView *v,
                                          VelaListLayout layout,
                                          VelaListDataSource source,
                                          uint64_t revision) {
  if (!vela_list_configure(&v->view, layout, source, revision))
    return false;
  double limit = v->scroll.limit;
  vela_scroll_configure(&v->scroll, v->scroll.offset, vela_list_extent(layout),
                        layout.bounds.height);
  if (limit != v->scroll.limit)
    vela_scroll_stop(&v->scroll);
  return true;
}
static inline bool vela_collection_begin(VelaCollectionView *v, double x,
                                         double y, int64_t now) {
  if (!vela_text_inside(v->view.layout.bounds, x, y))
    return false;
  v->downX = x;
  v->cancelled = false;
  vela_scroll_begin(&v->scroll, y, now);
  return true;
}
static inline bool vela_collection_move(VelaCollectionView *v, double x,
                                        double y, int64_t now) {
  if (fabs(x - v->downX) > 9.)
    v->cancelled = true;
  return vela_scroll_move(&v->scroll, y, now);
}
static inline bool vela_collection_end(VelaCollectionView *v, double x,
                                       double y, int64_t now, bool cancel,
                                       bool reducedMotion) {
  if (!v->scroll.tracking)
    return false;
  if (!cancel)
    vela_collection_move(v, x, y, now);
  bool moved = vela_scroll_end(&v->scroll, now, cancel, reducedMotion);
  if (!cancel && !moved && !v->cancelled)
    return vela_list_select(&v->view, (int)round(v->scroll.offset), x, y);
  return moved;
}
static inline void vela_collection_draw(VelaCollectionView *v, cairo_t *cr,
                                        unsigned color) {
  int offset = (int)round(v->scroll.offset);
  vela_list_draw(&v->view, cr, offset);
  if (v->scroll.limit > 0) {
    VelaRect r = vela_list_indicator(v->view.layout.bounds, offset,
                                     (int)v->scroll.limit);
    cairo_save(cr);
    vela_text_color(cr, color, (v->scroll.drag || v->scroll.coast) ? .74 : .31);
    vela_text_round(cr, r.x, r.y, r.width, r.height, 1.5);
    cairo_fill(cr);
    cairo_restore(cr);
  }
}

#ifdef __OBJC__
@protocol VelaCollectionViewDataSource
- (int)numberOfItemsInCollectionView:(VelaCollectionView *)collection;
- (void)collectionView:(VelaCollectionView *)collection
       willDisplayCell:(const VelaCell *)cell
             inContext:(cairo_t *)context;
@end
@protocol VelaCollectionViewDelegate
- (void)collectionView:(VelaCollectionView *)collection
    didSelectItemAtIndex:(int)index;
@end
// Own this binding for as long as the view exists. The binding does not
// retain its data source or delegate. Keep them alive until disposal.
typedef struct {
  VelaCollectionView collection;
  __unsafe_unretained id<VelaCollectionViewDataSource> dataSource;
  __unsafe_unretained id<VelaCollectionViewDelegate> delegate;
} VelaCollectionBinding;
static inline void vela_objc_display(void *p, cairo_t *cr,
                                     const VelaCell *cell) {
  VelaCollectionBinding *b = p;
  [b->dataSource collectionView:&b->collection
                willDisplayCell:cell
                      inContext:cr];
}
static inline void vela_objc_select(void *p, int index) {
  VelaCollectionBinding *b = p;
  [b->delegate collectionView:&b->collection didSelectItemAtIndex:index];
}
static inline bool vela_collection_bind(VelaCollectionBinding *b,
                                        VelaRect bounds, int columns,
                                        int rowHeight, uint64_t revision) {
  int count = [b->dataSource numberOfItemsInCollectionView:&b->collection];
  VelaListLayout layout = {bounds, count, columns, rowHeight};
  VelaListDataSource source = {b, vela_objc_display, vela_objc_select};
  return vela_collection_reload(&b->collection, layout, source, revision);
}
#endif
