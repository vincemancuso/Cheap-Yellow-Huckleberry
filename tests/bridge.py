"""Exercise generated HA conditions with synthetic journal data, no device access."""
import json, re, sys
from pathlib import Path
from jinja2 import Environment, StrictUndefined

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'home_assistant'))
from display_bridge import config, prefix

env = Environment(undefined=StrictUndefined)
now = 1800000000
states = {'sensor.example_sleep':'none','sensor.example_nursing':'none',
          'input_boolean.example_diaper_rash':'off'}
env.filters.update(to_json=json.dumps, regex_findall=lambda s,p:re.findall(p,s))
env.tests['match']=lambda s,p:bool(re.match(p,s))
env.globals.update(states=lambda k:states.get(k,'unknown'),is_state=lambda k,v:states.get(k)==v,
    has_value=lambda k:k in states,now=lambda:now,today_at=lambda:now-43200,
    as_timestamp=lambda x,d=0:x if x else d,state_attr=lambda *args:None)
actions=config['actions']
check,dispatch,ack,delay=actions[1]['then']
assert config['mode']=='queued' and not ack['data']['retain']
assert ack['data']['topic']==prefix+'ack'
def run(req):
    def evaluate(condition):
        template=condition if isinstance(condition,str) else condition['value_template']
        return env.from_string(template).render(req=req).strip()=='True'
    if not evaluate(check):return
    for branch in dispatch['choose']:
        if all(map(evaluate,branch['conditions'])):
            return branch['sequence'][0]['action']

# Two devices can use the same sequence number without sharing an ID.
for mac in (0x123456789abc,0xffffffffffff):
    req=dict(id=(mac<<15)|42,ts=now,cmd='log_bottle',milk='formula',half=8)
    assert run(req)=='huckleberry.log_bottle'
    assert env.from_string(ack['data']['payload']).render(req=req)==str(req['id'])
assert run(dict(req,half=0)) is None
assert run(dict(req,cmd='switch_nursing_side')) is None
now+=31
assert run(req) is None
events=[dict(start=now-60,end=now,description='',summary='Bottle (4 oz)')]
care=json.loads(env.from_string(actions[-1]['data']['payload']).render(
    journal={'calendar.example_events':{'events':events}}))
assert care['ts']==now and care['oz']==4
print('Existing bridge conditions, device IDs and care summary passed')

from display_bridge import generate, base
import yaml
sample = json.loads((base/'settings.example.json').read_text())
settings = {k:v.replace('example_', 'demo_') for k,v in sample.items()}
settings['device_id'] = 'a'*32
result = dict(generate(settings))
assert set(result)=={'diapers','care'}
for name, automation in result.items():
    text = yaml.safe_dump(automation)
    assert 'example_' not in text and 'CHILD_DEVICE_ID' not in text
    assert settings['device_id'] in text and settings['calendar'] in text
    assert yaml.safe_load(text)==automation
diapers = result['diapers']
assert diapers['mode']=='queued'
states['sensor.demo_diaper']='none'
events=[dict(start=now-20,description='Diaper: both'),dict(start=now-10,description='Diaper: dry')]
summary=json.loads(env.from_string(diapers['actions'][-1]['data']['payload']).render(
    diaper_calendar={settings['calendar']:{'events':events}}))
assert summary['count_today']==summary['wet_count_today']==summary['dirty_count_today']==1
try:
    dict(generate(sample))
except ValueError:
    pass
else:
    raise AssertionError('Unconfigured device ID accepted')
print('Automation generation and diaper summary passed')
