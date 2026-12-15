// A real Objective-C data source and delegate with no Foundation dependency.
#include "../sdk/VelaKit.h"
#include <assert.h>
#include <stdio.h>
extern Class objc_getClass(const char *name);
extern id class_createInstance(Class cls, size_t extra);
extern id object_dispose(id object);
__attribute__((objc_root_class))
@interface Shelf<VelaCollectionViewDataSource, VelaCollectionViewDelegate> {
  Class isa;
@public
  int drawn;
  int opened;
}
@end
@implementation Shelf
- (int)numberOfItemsInCollectionView:(VelaCollectionView *)v {
  (void)v;
  return 50000;
}
- (void)collectionView:(VelaCollectionView *)v
       willDisplayCell:(const VelaCell *)cell
             inContext:(cairo_t *)cr {
  assert(v && cell->index >= 0 && cell->index < 50000);
  drawn++;
  cairo_rectangle(cr, cell->bounds.x, cell->bounds.y, 24, 24);
  cairo_fill(cr);
}
- (void)collectionView:(VelaCollectionView *)v didSelectItemAtIndex:(int)index {
  (void)v;
  opened = index + 1;
}
@end
int main(void) {
  Shelf *owner = class_createInstance(objc_getClass("Shelf"), 0);
  assert(owner);
  VelaCollectionBinding b = {.dataSource = owner, .delegate = owner};
  assert(vela_collection_bind(&b, (VelaRect){0, 8, 400, 240}, 2, 60, 1));
  VelaCollectionView *v = &b.collection;
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 420, 280);
  cairo_t *cr = cairo_create(s);
  vela_collection_draw(v, cr, 0);
  assert(owner->drawn == 8);
  assert(vela_collection_begin(v, 290, 95, 100));
  assert(vela_collection_end(v, 290, 95, 125, false, false));
  assert(owner->opened == 4);
  assert(vela_collection_begin(v, 90, 210, 180));
  vela_collection_move(v, 90, 120, 260);
  vela_collection_end(v, 90, 120, 265, false, false);
  assert(v->scroll.coast && owner->opened == 4);
  assert(vela_scroll_advance(&v->scroll, 400));
  vela_collection_draw(v, cr, 0);
  assert(owner->drawn > 8 && owner->drawn < 23);
  assert(vela_collection_begin(v, 99, 80, 430));
  vela_collection_end(v, 99, 80, 446, false, false);
  assert(!v->scroll.coast && owner->opened == 4);
  vela_collection_dispose(v);
  cairo_destroy(cr);
  cairo_surface_destroy(s);
  object_dispose(owner);
  puts("PASS Objective-C delegate, 50,000 items, reuse, selection and "
       "interrupted momentum");
  return 0;
}
