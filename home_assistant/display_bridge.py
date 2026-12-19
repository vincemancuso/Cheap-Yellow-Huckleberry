"""Build the two Home Assistant automations locally, without an HA connection."""
from pathlib import Path
import json
import re
import yaml

base = Path(__file__).resolve().parent
prefix='huckleberry/care/'
choices=[]
def route(command, guard='true', **fields):
    choices.append(dict(conditions=[dict(condition='template',value_template="{{ req.get('cmd') == '"+command+"' and "+guard+" }}")],
        sequence=[dict(action='huckleberry.'+command,data=dict(device_id='CHILD_DEVICE_ID',**fields))]))
for timer in ['sleep','nursing']:
    for verb,states in [('start',['none','unknown']),('pause',['active']),('resume',['paused']),('complete',['active','paused']),('switch',['active'])]:
        if verb=='switch' and timer=='sleep': continue
        guard=f"states('sensor.example_{timer}') in {states}"
        fields={}
        if timer=='nursing' and verb=='start':
            guard+=" and req.get('side') in ['left','right']"
            fields['side']='{{ req.side }}'
        route('switch_nursing_side' if verb=='switch' else verb+'_'+timer,guard,**fields)
route('log_bottle',"req.get('milk') in ['formula','breast_milk','other'] and 1 <= req.get('half',0)|int(0) <= 32",
      amount='{{ req.half|int / 2 }}', units='oz',bottle_type='{{ req.milk }}')
config=dict(alias='Nursery care display',description='Baby Care display feeding and sleep. Non-retained commands with a short expiry.',mode='queued',max=12,
 triggers=[dict(trigger='mqtt',topic=prefix+'command',id='command'),
           dict(trigger='time_pattern',minutes='/2',id='poll'),
           dict(trigger='state',entity_id=['sensor.example_sleep','sensor.example_nursing','sensor.example_bottle'],id='change')],
 actions=[
   dict(variables=dict(req="{{ trigger.payload_json if trigger.id|default('') == 'command' and trigger.payload_json is mapping else {} }}")),
   {'if':["{{ req.get('cmd','refresh') != 'refresh' }}"],'then':[
        dict(condition='template',value_template="{{ (as_timestamp(now()) - req.get('ts',0)|int(0))|abs < 30 and req.get('id',0)|int(0)>0 }}"),
        dict(choose=choices,default=[dict(stop='Invalid action or timer state')]),
        dict(action='mqtt.publish',data=dict(topic=prefix+'ack',payload="{{ req.id | string }}",retain=False)),
        dict(delay='00:00:02')]},
   dict(condition='template',value_template="{{ has_value('calendar.example_events') }}"),
   dict(action='calendar.get_events',target=dict(entity_id='calendar.example_events'),data=dict(start_date_time="{{ (today_at() - timedelta(days=7)).isoformat() }}",end_date_time="{{ now().isoformat() }}"),response_variable='journal'),
   dict(action='mqtt.publish',data=dict(topic=prefix+'status',retain=True,payload=(base/'display_status.jinja').read_text()))])

def generate(settings):
    """Replace whole entity IDs in actions, state triggers and Jinja expressions."""
    sample = json.loads((base / 'settings.example.json').read_text())
    if set(settings) != set(sample):
        raise ValueError('Use exactly the fields in settings.example.json')
    if not re.fullmatch('[0-9a-f]{32}', settings['device_id']):
        raise ValueError('Expected a 32-character lowercase HA device ID')
    replacements = {'CHILD_DEVICE_ID': settings['device_id']}
    for key, original in sample.items():
        if key == 'device_id':
            continue
        domain = original.split('.')[0]
        if not re.fullmatch(domain + r'\.[a-z0-9_]+', settings[key]):
            raise ValueError(f'{key} must be a {domain} entity ID')
        replacements[original] = settings[key]
    if len(set(settings.values())) != len(settings):
        raise ValueError('Each sensor must be distinct')
    pattern = re.compile('|'.join(map(re.escape, replacements)))
    diapers = yaml.safe_load((base / 'diapers.yaml').read_text())
    diapers['actions'][-1]['data']['payload'] = (base / 'diaper_status.jinja').read_text()
    for name, automation in [('care', config), ('diapers', diapers)]:
        rendered = pattern.sub(lambda m: replacements[m.group()], json.dumps(automation))
        yield name, json.loads(rendered)


if __name__ == '__main__':
    settings = json.loads((base / 'settings.json').read_text())
    output = base / 'generated'
    output.mkdir(exist_ok=True)
    for name, automation in generate(settings):
        path = output / (name + '.yaml')
        path.write_text(yaml.safe_dump(automation, sort_keys=False, width=120))
        print('Generated', path.name)
