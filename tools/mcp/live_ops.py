"""Bounded live state admission and retained actual receipt operations."""
from runtime import RuntimeErrorDetail
SCHEMAS={name:{'type':'object','properties':{},'required':[],'additionalProperties':False} for name in ('read_live_host_state',)}
DESCRIPTIONS={'read_live_host_state':'Read the live state and economic fence receipt from the actual bound Mainthread runtime.'}
def validate(op,args):
    if op not in SCHEMAS or not isinstance(args,dict) or args:raise RuntimeErrorDetail('invalid_args','Live state operation requires exact empty arguments')
def receipt(status):
    if not isinstance(status,dict) or not isinstance(status.get('live_state'),dict):raise RuntimeErrorDetail('missing_native_receipt','Actual Root live state receipt is missing')
    data=status['live_state']
    for name in ('active','locked','unknown','economic_fence_locked'):
        if type(data.get(name)) is not bool:raise RuntimeErrorDetail('invalid_native_receipt','Live native receipt boolean missing: '+name)
    if not isinstance(data.get('cause'),str):raise RuntimeErrorDetail('invalid_native_receipt','Live native cause missing')
    return data.copy()
