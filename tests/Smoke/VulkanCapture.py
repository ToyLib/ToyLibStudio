"""VK reference capture. Run in a Release CMake Makefiles build directory."""
import json
from pathlib import Path
import shlex
import subprocess

commands = json.loads(Path("compile_commands.json").read_text())
objects = []


def compilefile(source, name, changes):
    entry = next(x for x in commands if x["file"].endswith("/" + source))
    path = Path(entry["file"])
    text = path.read_text()
    for before, after in changes:
        if text.count(before) != 1:
            raise RuntimeError(f"Update capture hook in {path}: {before}")
        text = text.replace(before, after)
    compile_source(entry, name, text)


def compile_source(entry, name, text):
    args = shlex.split(entry["command"])
    cpp = Path(name + ".cpp")
    cpp.write_text(text)
    obj = name + ".o"
    subprocess.run(args[:args.index("-o")] + ["-I" + str(Path(entry["file"]).parent),
                   "-c", str(cpp), "-o", obj], check=True)
    objects.append(obj)


def capture(frames):
    condition = " || ".join(f"n=={f}" for f in frames)
    # Instrument build-local copies only. The regular renderer never reads back the swapchain.
    compilefile('VKSwapchain.cpp','PushSwap',[('sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;', '''if(!(sc.caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) std::abort();
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;''')])
    compilefile('VKFrameContext.cpp','PushFrame',[('    VkResult er = vkEndCommandBuffer(frame.cmd);','''
    static int n=0;
    VkBuffer dst{}; VkDeviceMemory mem{};
    auto w=mScreen.Extent().width,h=mScreen.Extent().height;
    ++n;
    if(''' + condition + '''){
        if(w!=1280 || h!=720 || mScreen.ColorFormat()!=VK_FORMAT_B8G8R8A8_UNORM) std::abort();
        if(!vkutil::CreateBuffer_HostVisible(mContext.PhysicalDevice(),mContext.Device(),w*h*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT,dst,mem)) std::abort();
        VkImageMemoryBarrier b{};
        b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.image=mScreen.Image(mImageIndex);b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        b.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        b.oldLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        vkCmdPipelineBarrier(frame.cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
        VkBufferImageCopy c{};c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};c.imageExtent={w,h,1};
        vkCmdCopyImageToBuffer(frame.cmd,b.image,b.newLayout,dst,1,&c);
        std::swap(b.oldLayout,b.newLayout);b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;b.dstAccessMask=0;
        VkMemoryBarrier m{};m.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER;m.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;m.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(frame.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,1,&m,0,nullptr,1,&b);
    }
    VkResult er = vkEndCommandBuffer(frame.cmd);'''),('    VkPresentInfoKHR pi{};', '''    if(dst){
        vkWaitForFences(mContext.Device(),1,&frame.inFlight,VK_TRUE,UINT64_MAX);
        void *p{};
        if(vkMapMemory(mContext.Device(),mem,0,w*h*4,0,&p)!=VK_SUCCESS) std::abort();
        fprintf(stderr,"capture %ux%u fmt %d\\n",w,h,mScreen.ColorFormat());
        FILE* f=fopen(("Push"+std::to_string(n)+".raw").c_str(),"wb");
        if(!f || fwrite(p,1,w*h*4,f)!=w*h*4) std::abort();
        fclose(f);
        vkUnmapMemory(mContext.Device(),mem);vkDestroyBuffer(mContext.Device(),dst,nullptr);vkFreeMemory(mContext.Device(),mem,nullptr);
    }
    VkPresentInfoKHR pi{};''')])


def link_capture(target="GameApp", project=None):
    link = shlex.split(Path(f"CMakeFiles/{target}.dir/link.txt").read_text())
    output = link.index("-o")
    subprocess.run([a for a in link[:output] if not a.endswith(".o") or (project and f"/{project}.dir/" in a)] +
                   objects + ["-o", "PushCapture"] + link[output+2:], check=True)
