typedef enum { gate_blocked = -2, gate_released = 3 } GateState;
typedef GateState GateView;
#ifdef __cplusplus
extern "C" {
#endif
extern GateState read_gate(void);
extern GateView read_gate(void);
#ifdef __cplusplus
}
#endif
