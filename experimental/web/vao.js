// Emscripten's -sFULL_ES2 remembers which vertex arrays are read from plain memory (the HUD's and the menus') once for the whole context. They belong to the bound
// vertex array object: without this, the road and the cars (each its own object) were drawn from the HUD's last pointers.
// (the emscripten_ names: the ones a look-up by name, the engine's, ends at)
addToLibrary({
  emscripten_glBindVertexArray__deps: ['$GL'],
  emscripten_glBindVertexArray: (id) => {
    var c = GL.currentContext, vao = GL.vaos[id];
    c.plainBuffers ??= c.clientBuffers; // (object 0's)
    c.clientBuffers = vao ? (vao.plainBuffers ??= c.plainBuffers.map(() => ({ enabled: false, clientside: false, size: 0, type: 0, normalized: 0, stride: 0, ptr: 0, vertexAttribPointerAdaptor: null }))) : c.plainBuffers;
    GLctx.bindVertexArray(vao);
    var ibo = GLctx.getParameter(0x8895 /* ELEMENT_ARRAY_BUFFER_BINDING */);
    GLctx.currentElementArrayBufferBinding = ibo ? (ibo.name | 0) : 0;
  },
  emscripten_glBindVertexArrayOES: 'emscripten_glBindVertexArray',
});
