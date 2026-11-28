"""Generate the particle canvas and compact two-control toolbar."""
import json
from pathlib import Path
import sys
from PIL import Image, ImageFont, ImageDraw


def render(folder):
    config=json.loads((folder/'water.json').read_text(encoding='utf-8'))
    scene_path=folder/'main.json'
    scene=json.loads(scene_path.read_text(encoding='utf-8'))
    scene['swipe']=False
    Image.new('RGB',(480,432),config['background']).save(folder/'canvas.png')
    font_path=str(folder/'fonts/NotoSansKR-Regular.otf')
    font=ImageFont.truetype(font_path,config['font_size'])
    message=Image.new('RGBA',(180,120))
    left,top,right,bottom=font.getbbox(config['text'])
    ImageDraw.Draw(message).text(((180-(right-left))/2-left,74-bottom),config['text'],font=font,fill=config['text_color'])
    message.save(folder/'message.png')
    objects=[dict(type='image',name='water_surface',x=0,y=0,w=480,h=432,
                  image='canvas.png',codec='store',bind='water_surface'),
             dict(type='container',name='controls',x=0,y=432,w=480,h=48,bg_color='#0D1728'),
             dict(type='label',name='strength_title',text='파도',x=10,y=443,w=36,h=27,font_size=15,fg_color='#A7BAD3'),
             dict(type='button',name='strength_readout',text='5',font_charset='0123456789',
                  x=50,y=438,w=150,h=36,font_size=20,fg_color='#69ACFF',bg_color='#1A2940',radius=9,
                  bind='strength_readout',bind_target='text',callback='edit_strength')]
    objects.append(dict(type='button',name='viscosity',x=242,y=438,w=150,h=36,
                        text='점성:낮음',font_charset='점성:낮음보통높음',font_size=15,radius=9,
                        bg_color='#1A2940',fg_color='#C1D6F2',bind='viscosity_readout',bind_target='text',
                        callback='cycle_viscosity'))
    objects.append(dict(type='image',name='floating_message',
                        x=dict(default=150,min=-90,max=480),y=dict(default=166,min=-120,max=480),
                        w=180,h=120,image='message.png',codec='store',rotation=dict(default=0,min=-40,max=40)))
    objects.append(dict(type='layer',name='strength_editor',x=0,y=0,w=480,h=480,
                        hidden=True,bind='strength_editor',bind_target='visible',
                        bg_color='#000000',bg_opacity=170))
    objects.append(dict(type='container',name='number_pad',parent_name='strength_editor',
                        x=24,y=80,w=432,h=316,bg_color='#101C2E',radius=18))
    objects.append(dict(type='label',name='strength_edit_text',parent_name='number_pad',
                        x=16,y=16,w=300,h=42,text='5',font_charset='0123456789_',font_size=30,
                        fg_color='#E9F2FF',bind='strength_edit_text',bind_target='text'))
    objects.append(dict(type='button',name='edit_cancel',parent_name='number_pad',
                        x=340,y=16,w=76,h=40,text='닫기',font_size=16,bg_color='#263752',
                        fg_color='#BACDE5',radius=9,callback='cancel_strength'))
    for digit in range(1,10):
        objects.append(dict(type='button',name=f'digit_{digit}',parent_name='number_pad',
                            x=16+((digit-1)%3)*140,y=72+((digit-1)//3)*56,w=120,h=48,
                            text=str(digit),font_size=24,bg_color='#21354F',fg_color='#F1F6FF',radius=10,
                            events=[dict(event='click',action='call',callback='enter_digit',arg=digit)]))
    for name,label,x,callback,arg in [('edit_delete','지움',16,'delete_digit',None),
                                      ('digit_0','0',156,'enter_digit',0),
                                      ('edit_apply','적용',296,'apply_strength',None)]:
        event=dict(event='click',action='call',callback=callback)
        if arg is not None:event['arg']=arg
        objects.append(dict(type='button',name=name,parent_name='number_pad',x=x,y=240,w=120,h=48,
                            text=label,font_size=20,bg_color='#245EEA' if name=='edit_apply' else '#263752',
                            fg_color='#FFFFFF',radius=10,events=[event]))
    objects.append(dict(type='label',name='edit_status',parent_name='number_pad',x=16,y=294,w=400,h=20,
                        text='숫자입력후적용',font_charset='숫자를입력후적용하세요값이너무큽니다',font_size=12,
                        fg_color='#9AB2D1',bind='edit_status',bind_target='text'))
    scene['objects']=objects
    scene_path.write_text(json.dumps(scene,ensure_ascii=False,indent=2),encoding='utf-8')


if __name__=='__main__':
    render(Path(sys.argv[1]))
