### Chapter 1

* 窗口和surface的创建都借助的SDL第三方库，这一点和glfw类似，window和surface的创建都应该由窗口管理库完成。
* 销毁swapchain应该是先销毁imageView再是swapchainImage，防止悬空。
* 同步基础的第一点就是cpu与gpu之间同步是fence(vkWaitForFences等待fence别设置为signaled，需要记住的是再次使用前需要手动reset), gpu与gpu之间同步是用semaphore.
* 一个gpu operation仅仅可以释放一个semaphore，但是多个cmd可以wait一个semaphore.
* 万能的pipeline barriers，既可以做image transition，又可以进行commands同步（单个command buffer内部的同步）
* dynamic rendering可以消除冗余的render pass.
* vkQueueSubmit2需要submitInfo2, submitInfo2需要vkSemaphoreSubmitInfo和vkCommandBufferSubmitInfo.

#### swapchain image reuse

这里重点聊一个swapchain image reuse的问题，核心原因在vkQueuePresent没有机制来保证他的operation结束了，我们只能间接通过vkAcquireNextImageKHR来保证对应index的swapchain image present结束。所以常见错误是FRAME IN FLIGHT数量的renderfinished semaphore(也就是swapchain present等待的semaphore)。这里不能保证vkQueueSubmit的signal的semaphore是否还在被present使用。
修改方法也很简单，将swapchain wait（vkQueueSubmit2 signal）的semaphore数量修改成和swapchain image count数量挂钩的即可。

最后一点，官方文档提到VK_EXT_swapchain_maintenance1这个拓展，提供了一个带有signaled fence版本的vkQueuePresent，可以确保上面问题正确处理的同时，还能保证在shutdown clean resource的时候，swapchain资源是没有被占用的。



### Chapter2 Drawing with compute

