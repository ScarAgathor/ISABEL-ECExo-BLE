
#ifndef BLELINK_H
#define BLELINK_H

void bleLinkInit(void);
int bleLinkNotify(const uint8_t *data, size_t len);

#endif