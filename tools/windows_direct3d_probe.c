/* Original API workload. Success needs actual D3D11 resource operations,
 * not merely loading a DLL or successfully drawing with GDI/Metal elsewhere.
 * Native GPU execution/presentation need separate evidence even if this passes.
 */
#define COBJMACROS
#include <stdarg.h>
#include "windef.h"
#include "winbase.h"
#include "initguid.h"
#include "d3d11.h"

void wincarry_entry(void)
{
    ID3D11Device *device=0;
    ID3D11DeviceContext *context=0;
    D3D_FEATURE_LEVEL level=0;
    D3D_FEATURE_LEVEL requested[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_0};
    HRESULT status=D3D11CreateDevice(0,D3D_DRIVER_TYPE_HARDWARE,0,0,requested,2,
                                    D3D11_SDK_VERSION,&device,&level,&context);
    if(FAILED(status))ExitProcess((UINT)status);
    if(!device||!context||level<D3D_FEATURE_LEVEL_10_0)ExitProcess(51);
    D3D11_TEXTURE2D_DESC desc={0};
    desc.Width=64;desc.Height=64;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ID3D11Texture2D *texture=0,*staging=0;
    if(FAILED(ID3D11Device_CreateTexture2D(device,&desc,0,&texture)))ExitProcess(52);
    ID3D11RenderTargetView *view=0;
    if(FAILED(ID3D11Device_CreateRenderTargetView(device,(ID3D11Resource *)texture,0,&view)))ExitProcess(53);
    const FLOAT color[]={1.0f,0.0f,1.0f,1.0f};
    ID3D11DeviceContext_ClearRenderTargetView(context,view,color);
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(ID3D11Device_CreateTexture2D(device,&desc,0,&staging)))ExitProcess(54);
    ID3D11DeviceContext_CopyResource(context,(ID3D11Resource *)staging,(ID3D11Resource *)texture);
    D3D11_MAPPED_SUBRESOURCE mapped={0};
    if(FAILED(ID3D11DeviceContext_Map(context,(ID3D11Resource *)staging,0,D3D11_MAP_READ,0,&mapped)))ExitProcess(55);
    if(!mapped.pData||mapped.RowPitch<64*4)ExitProcess(56);
    for(UINT y=0;y<64;++y)for(UINT x=0;x<64;++x)
        if(*(const UINT *)((const BYTE *)mapped.pData+y*mapped.RowPitch+x*4)!=0xffff00ff)ExitProcess(57);
    ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)staging,0);
    ID3D11RenderTargetView_Release(view);
    ID3D11Texture2D_Release(staging);ID3D11Texture2D_Release(texture);
    ID3D11DeviceContext_Release(context);ID3D11Device_Release(device);
    ExitProcess(42);
}
