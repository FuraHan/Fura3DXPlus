/* (net.c only: after its zlib.h) the race packets go to this machine alone: sent as they are, deflating 60 a second is for a real network */
#undef deflateInit2
#define deflateInit2(...) (-1)
