'use strict';
window.addEventListener('error', event => { document.body.dataset.outcome = event.message; });
const testUUID = '069de870-e6b0-4239-8db9-64489b46c125';
let testRole = 'customer';
let failedApply = false;
let replay = false;
let legacy = false;
let orderStatus = 'reserved';
const gets = [];
const posts = [];
let conflict = false;
let paymentTries = 0;
let maintenance = false;
let historyData = [];
let holdHistory;
let rejectAdmin;
let admission = {};
let reportSummary = {session_count:2, capacity:40, sold_seats:20,
  reserved_seats:3, sales_amount:1200000, refund_amount:100000, net_revenue:1100000, occupancy_percent:50};
window.fetch = async (target, options) => {
  const url = new URL(target,'http://localhost');
  const post = options.method === 'POST';
  const params = post ? new URLSearchParams(options.body) : url.searchParams;
  const action = params.get('action');
  if (url.pathname !== '/cgi-bin/cinema.cgi' || (post && url.search)) throw new Error('URL');
  if (options.credentials !== 'same-origin') throw new Error('Cookie scope');
  if (post) posts.push(options.body);
  else gets.push(url.search.slice(1));
  const ok = data => Response.json({success:true, data, action}, {status:action === 'reserve' ? 201 : 200});
  const fail = (status,code) => Response.json({success:false,code,error:'Error'}, {status});
  if (action === 'me') {
    if (legacy) return fail(404, 'UNKNOWN_ACTION');
    return testRole ? ok({id:1,name:'Тест',role:testRole}) : fail(401,'UNAUTHORIZED');
  }
  if (action === 'login') {
    testRole = params.get('email').split('@')[0];
    return ok({});
  }
  if (action === 'register') {
    if (legacy) return fail(404, 'UNKNOWN_ACTION');
    if (params.get('email') === 'invalid@example.org') return fail(400, 'INVALID_PARAMETER');
    if (params.get('email') === 'taken@example.org') return fail(409, 'EMAIL_ALREADY_EXISTS');
    return ok({id:2});
  }
  if (action === 'logout') {
    testRole = null;
    return ok({});
  }
  if (maintenance && post) return fail(503,'MAINTENANCE_MODE');
  if (action === 'reports') return ok({summary:reportSummary});
  if (action === 'halls') return ok([{id:7,name:'Зал А'}, {id:8,name:'Зал Б'}]);
  if (action === 'hall_seats') return ok([1,2,3,4,5,6].map(id => ({
    id, hall_id:7, row_number:1, seat_number:id, seat_type:id === 4 ? 'vip' : 'standard'
  })));
  if (['add_seat','update_seat','delete_seat','save_hall','delete_hall','save_film','delete_film',
      'create_session','move_session','delete_session'].includes(action)) {
    if (rejectAdmin) return fail(409,rejectAdmin);
    return ok({id:Number(params.get('id') || params.get('seat_id') ||
      params.get('session_id') || params.get('film_id') || params.get('hall_id') || 9)});
  }
  if (action === 'find_customer') return params.get('email') === 'anna@example.org' ?
    ok({id:2,name:'Анна Волкова',email:'anna@example.org'}) : fail(404,'CUSTOMER_NOT_FOUND');
  if (action === 'orders') {
    const list = historyData;
    if (holdHistory) await holdHistory;
    return ok(list);
  }
  if (action === 'compensate_payment') return ok({order_id:testUUID, amount:110000, status:'succeeded', ticket_id:null});
  if (action === 'order') {
    if (params.get('order_id') !== testUUID) return fail(404,'ORDER_NOT_FOUND');
    return ok({id:testUUID,customer_id:1,session_id:1,status:orderStatus,total_amount:110000,
      expires_at:new Date(Date.now()+360000).toISOString(),
      items:[5,6].map(seat_id => ({seat_id,price:55000})),
      tickets:orderStatus === 'reserved' ? [] : [5,6].map(seat_id => ({id:'T'+seat_id,seat_id,
        status:seat_id === 5 && orderStatus === 'partially_refunded' ? 'cancelled' : 'issued'}))});
  }
  if (action === 'movies') return ok([{id:1,title:'Премьера',genre:'Драма',age_rating:6,duration_minutes:90}]);
  if (action === 'sessions') return ok([1,2].map(id => ({
    id, film_id:1, film_title:'Премьера', hall_id:7, hall_name:'Зал А', starts_at:'2099-12-0' + id + 'T21:15:00Z',
    base_price:'550.50', available_seats:3,
  })));
  if (action === 'seats') {
    if (params.get('session_id') === '2') return fail(404,'SESSION_NOT_FOUND');
    return ok([4,5,6].map(id => ({id, row_number:1, seat_number:id, seat_type:id === 5 ? 'vip' : undefined,
      status:conflict && id === 4 ? 'reserved' : 'available'})));
  }
  if (action === 'reserve') {
    if (!conflict) {
      conflict = true;
      return fail(409,'SEAT_UNAVAILABLE');
    }
    orderStatus = 'reserved';
    return ok({id:testUUID,session_id:1,status:'reserved',total_amount:110000,
      expires_at:new Date(Date.now()+360000).toISOString(),
      items:[5,6].map(seat_id => ({seat_id,price:55000}))});
  }
  if (action === 'pay') {
    if (replay) {
      orderStatus = 'partially_refunded';
      return ok({order_id:testUUID,order_status:orderStatus,
        payment:{amount:110000,status:'succeeded'},tickets:[]});
    }
    if (failedApply) return ok({order_id:testUUID,order_status:'expired',
      payment:{amount:110000,status:'unapplied'},tickets:[]});
    if (++paymentTries === 1) throw new TypeError('Network error');
    const failed = paymentTries === 2;
    if (!failed) orderStatus = 'paid';
    return ok({order_id:testUUID,order_status:failed ? 'reserved':'paid',
      payment:{amount:110000,status:failed ? 'failed':'succeeded'},
      tickets:failed ? [] : [5,6].map(seat_id => ({id:'T'+seat_id, order_id:testUUID,
        session_id:1,seat_id,price:55000,status:'issued'}))});
  }
  if (action === 'refund') {
    orderStatus = 'partially_refunded';
    return ok({status:'succeeded',order_id:testUUID,ticket_id:'T5',amount:55000,ticket_status:'cancelled',order_status:orderStatus});
  }
  if (action === 'validate_ticket') return ok({id:'T6',order_id:testUUID,session_id:1,seat_id:6,status:'used',film_title:'Премьера',hall_name:'Зал А',row_number:1,seat_number:6,...admission});
  throw new Error(action);
};
