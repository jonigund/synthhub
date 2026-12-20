#ifndef SHFW_PACK_HOST_H
#define SHFW_PACK_HOST_H
#include "shfw_abi.h"
extern const ShfwHost *shfw_pack_host; /* definido por create() do pacote */
/* Chamar no início de init e de process_block, antes de o firmware desenhar. */
void shfw_pack_bind_display(void);
#endif
